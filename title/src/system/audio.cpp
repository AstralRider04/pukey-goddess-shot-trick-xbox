// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

#include "system/audio.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <string>
#include <vector>
#include <xodk.hpp>

#include "system/crashguard.hpp"
#include "menus/settings.hpp"

// The kernel's (XODK links it; its header is not in the SDK's include folder).
extern "C" __declspec(dllimport) void __attribute__((__stdcall__)) MmLockUnlockPhysicalPage(uintptr_t physicalAddress, unsigned char ucUnlock);

namespace apu = xodk::audio::apu;
namespace memory = xodk::runtime::memory;

namespace audio {
namespace {

constexpr int RING = 6;                    // buffers a stream reads ahead into (two of them queued on the voice)
constexpr uint32_t RING_BLOCKS = 512;      // ADPCM blocks a buffer: 0.68 s at 48 kHz
constexpr uint32_t BLOCK_BYTES = 36;       // a channel's block
constexpr float MUSIC_GAIN = 1.0f;         // the game's sound classes (SC_BGM, SC_SE, SC_Voice) and mix are all at 1
constexpr Uint32 TICK_MS = 10;
constexpr size_t KEEP_BYTES = 32 * 1024;   // sounds up to this size stay in memory once read (1.2 MB were all played); longer ones share slots
constexpr int MIDDLE_SLOTS = 10;           // memory for the sounds up to MIDDLE_BYTES: read into a free slot when played
constexpr size_t MIDDLE_BYTES = 96 * 1024;
constexpr int LONG_SLOTS = 3;              // and for the longer ones (most voice lines)
constexpr size_t SLOT_BYTES = 520 * 1024;  // the longest sounds: PAST_010_080 (517 KB), PAST_000_020 (463 KB), Footstep_Outside (441 KB); a longer one is lost
constexpr int SLOT_COUNT = MIDDLE_SLOTS + LONG_SLOTS;
constexpr uint32_t POOL_VOICES = 32;       // sounds at once: a count's ticks last 0.5 s and come up to 15 a second for each drinker
constexpr float LATE_SECONDS = 0.06f;      // a sound heard this long after it was asked for goes to the log

enum BufferState : int { FREE, FILLED, QUEUED };

// What a WAV file of tools/xbadpcm holds: its format and where its blocks are.
struct WavInfo {
    uint32_t m_u32Rate = 0;
    uint16_t m_u16Channels = 0;
    uint32_t m_u32DataOffset = 0;
    uint32_t m_u32DataBytes = 0;
};

bool ReadWavInfo(SDL_IOStream *pFile, WavInfo &info)
{
    uint8_t aHeader[12];
    if (SDL_ReadIO(pFile, aHeader, 12) != 12 || std::memcmp(aHeader, "RIFF", 4) != 0 || std::memcmp(aHeader + 8, "WAVE", 4) != 0)
        return false;
    for (;;) {
        uint8_t aChunk[8];
        if (SDL_ReadIO(pFile, aChunk, 8) != 8)
            return false;
        uint32_t u32Bytes;
        std::memcpy(&u32Bytes, aChunk + 4, 4);
        Sint64 at = SDL_TellIO(pFile);
        if (std::memcmp(aChunk, "fmt ", 4) == 0) {
            uint8_t aFmt[16];
            if (SDL_ReadIO(pFile, aFmt, 16) != 16)
                return false;
            uint16_t u16Tag;
            std::memcpy(&u16Tag, aFmt, 2);
            std::memcpy(&info.m_u16Channels, aFmt + 2, 2);
            std::memcpy(&info.m_u32Rate, aFmt + 4, 4);
            if (u16Tag != 0x0069 || info.m_u16Channels < 1 || info.m_u16Channels > 2)
                return false;
        } else if (std::memcmp(aChunk, "data", 4) == 0) {
            info.m_u32DataOffset = static_cast<uint32_t>(at);
            info.m_u32DataBytes = u32Bytes;
            return info.m_u32Rate != 0;
        }
        if (SDL_SeekIO(pFile, at + u32Bytes + (u32Bytes & 1), SDL_IO_SEEK_SET) < 0)
            return false;
    }
}

std::string DataPath(const char *pszFolder, const char *pszName)
{
    const char *pszBase = SDL_GetBasePath();
    return std::string(pszBase != nullptr ? pszBase : "") + "data\\" + pszFolder + "\\" + pszName + ".wav";
}

// One song on one stream voice: its file, and the ring of buffers read ahead of the voice.
struct Stream {
    apu::Voice m_Voice{};
    bool m_bVoiceMade = false;
    SDL_IOStream *m_pFile = nullptr;
    WavInfo m_Info;
    std::string m_Name;
    bool m_bLoop = true;
    uint32_t m_u32Position = 0;     // bytes of the data read
    uint64_t m_u64PlayedBytes = 0;  // bytes the voice has played, counted from the data's start (looping on)
    Uint64 m_PlayedAt = 0;          // when its last buffer finished
    bool m_bEnded = false;          // a jingle read to its end
    uint8_t *m_paMemory[RING] = {};
    apu::Buffer m_aBuffers[RING];
    BufferState m_aStates[RING] = {};
    uint32_t m_aSizes[RING] = {};
    int m_iFillIndex = 0, m_iQueueIndex = 0, m_iPlayIndex = 0;
    std::atomic<int> m_Played{0};
    float m_flGain = 0, m_flTarget = 0, m_flRate = 0;  // fade: m_flGain moves to m_flTarget at m_flRate a second
    bool m_bStopWhenSilent = false;
    bool m_bActive = false;
};

void OnBufferPlayed(apu::Voice *, void *pContext)
{
    static_cast<Stream *>(pContext)->m_Played++;
}

struct Command {
    enum Type { MUSIC, STOP_MUSIC, VOLUME, SOUND, STOP_SOUND, PRELOAD, PRELOAD_LINE } m_Type;
    std::string m_Name;
    float m_flA = 0, m_flB = 0;
    bool m_bLoop = true;
    bool m_bKeepPlace = false;
    Uint64 m_Posted = 0;  // when it was asked for
};

// A sound to play. The voice pool keeps a pointer to the apu::Sound's buffer and the buffer's pages locked until the
// voice is given another buffer, so memory a voice has played is never freed (freeing it hung the title on xemu: the
// next buffer on that voice unlocked pages through a dangling pointer). Short sounds keep their own memory. Longer
// ones are read into one of SLOT_COUNT fixed blocks, each through an apu::Sound made once for that sound and slot and never
// changed or freed, so a voice that still has it mapped only ever unlocks exactly what it locked.
struct LoadedSound {
    apu::Sound *m_pSound = nullptr;  // what is played (null: did not load)
    void *m_pMemory = nullptr;       // a short sound's own memory
    int m_iSlot = -1;                // a long sound's slot while its samples are in it
    uint32_t m_u32VoiceNumber = apu::NO_POOL_VOICE;
    apu::Sound m_Own{};           // a short sound's
    float m_flSeconds = 0;        // how long it lasts
};

struct Slot {
    void *m_pMemory = nullptr;
    size_t m_nCapacity = 0;
    std::string m_Owner;          // the sound in it
    Uint64 m_Used = 0;            // when it was last played (the oldest free slot is taken)
};

SDL_Thread *g_pThread = nullptr;
SDL_Mutex *g_pMutex = nullptr;
SDL_Mutex *g_pDisc = nullptr;  // see LockDisc
std::atomic<SDL_ThreadID> g_DiscOwner{0};
int g_iDiscDepth = 0;                   // under the disc's mutex
std::atomic<bool> g_DiscWanted{false};  // the audio thread has something to read now: the others let it go first
// The main thread's use of the disc since the last frame (FrameTook): for the log's slow frames. Only that thread touches them.
SDL_ThreadID g_MainThread = 0;
Uint64 g_DiscHeldSince = 0, g_DiscHeldNs = 0, g_DiscWaitedNs = 0;
int g_iDiscReads = 0;
int g_iLoadsAhead = 0, g_iLoadsHere = 0;  // pictures loaded this frame (EventPack::Load): read ahead by the thread, and read by the main thread
float g_flLoadMs = 0;
std::vector<Command> g_Commands;
std::atomic<bool> g_Quit{false};
std::map<std::string, bool> g_PlayingSounds;  // under the mutex: what SoundPlaying answers
std::string g_SpokenLine;                     // under the mutex: the voice line begun last, and when
Uint64 g_SpokenAt = 0;
std::map<std::string, int> g_PendingSounds;   // under the mutex: plays ordered and not yet taken by the audio thread

Stream g_aStreams[2];
int g_iCurrent = -1;                  // the stream playing the BGM (the other fades out)
float g_flVolume = 1, g_flVolumeTarget = 1, g_flVolumeRate = 0;
apu::VoicePool *g_pPool = nullptr;
std::map<std::string, LoadedSound> g_Sounds;
Slot g_aSlots[SLOT_COUNT];
std::map<std::string, apu::Sound> g_SlotSounds;  // "name@slot": made once, never changed (see LoadedSound)

void CloseStream(Stream &stream)
{
    if (stream.m_bVoiceMade) {
        apu::DestroyVoice(stream.m_Voice);
        stream.m_bVoiceMade = false;
    }
    if (stream.m_pFile != nullptr) {
        SDL_LockMutex(g_pDisc);
        SDL_CloseIO(stream.m_pFile);
        SDL_UnlockMutex(g_pDisc);
        stream.m_pFile = nullptr;
    }
    stream.m_bActive = false;
    stream.m_Name.clear();
}

// Reads the stream's next buffer's worth of blocks into memory, looping or padding the end with silence (zero blocks
// decode to silence).
void Fill(Stream &stream, int iIndex)
{
    uint32_t u32Want = RING_BLOCKS * BLOCK_BYTES * stream.m_Info.m_u16Channels;
    uint8_t *pu8Into = stream.m_paMemory[iIndex];
    uint32_t u32Written = 0;
    while (u32Written < u32Want) {
        if (stream.m_u32Position >= stream.m_Info.m_u32DataBytes) {
            if (!stream.m_bLoop) {
                std::memset(pu8Into + u32Written, 0, u32Want - u32Written);
                stream.m_bEnded = true;
                break;
            }
            stream.m_u32Position = 0;
        }
        uint32_t u32Count = std::min(u32Want - u32Written, stream.m_Info.m_u32DataBytes - stream.m_u32Position);
        if (SDL_SeekIO(stream.m_pFile, stream.m_Info.m_u32DataOffset + stream.m_u32Position, SDL_IO_SEEK_SET) < 0 ||
            SDL_ReadIO(stream.m_pFile, pu8Into + u32Written, u32Count) != u32Count) {
            std::memset(pu8Into + u32Written, 0, u32Want - u32Written);
            stream.m_bEnded = true;
            break;
        }
        u32Written += u32Count;
        stream.m_u32Position += u32Count;
    }
    stream.m_aSizes[iIndex] = u32Want;
    stream.m_aBuffers[iIndex] = apu::Buffer{pu8Into, u32Want};
    stream.m_aStates[iIndex] = FILLED;
}

// Where the stream's voice is in its data now, in bytes, block-aligned: what its finished buffers held, and the time
// since the last one finished.
uint32_t PlayingAt(const Stream &stream)
{
    if (!stream.m_bActive || stream.m_Info.m_u32DataBytes == 0)
        return 0;
    uint32_t u32Block = BLOCK_BYTES * stream.m_Info.m_u16Channels;
    double dblPerSecond = static_cast<double>(stream.m_Info.m_u32Rate) / 64.0 * u32Block;  // 64 samples a block
    double dblSince = stream.m_PlayedAt != 0 ? static_cast<double>(SDL_GetTicksNS() - stream.m_PlayedAt) / 1e9 : 0.0;
    uint64_t u64At = stream.m_u64PlayedBytes + static_cast<uint64_t>(std::min(dblSince, 0.68) * dblPerSecond);
    return static_cast<uint32_t>(u64At % stream.m_Info.m_u32DataBytes) / u32Block * u32Block;
}

bool OpenStream(Stream &stream, const std::string &name, bool bLoop, uint32_t u32StartBytes = 0)
{
    CloseStream(stream);
    std::string path = DataPath("music", name.c_str());
    stream.m_pFile = SDL_IOFromFile(path.c_str(), "rb");
    if (stream.m_pFile == nullptr || !ReadWavInfo(stream.m_pFile, stream.m_Info)) {
        std::printf("audio: %s did not open\n", path.c_str());
        CloseStream(stream);
        return false;
    }
    if (stream.m_paMemory[0] == nullptr)
        for (auto &block : stream.m_paMemory)
            block = static_cast<uint8_t *>(memory::AllocateContiguous(RING_BLOCKS * BLOCK_BYTES * 2, memory::CacheMode::WRITE_COMBINED));
    apu::Format format{stream.m_Info.m_u32Rate, static_cast<uint8_t>(stream.m_Info.m_u16Channels), 0, apu::Codec::ADPCM, apu::VoiceType::STREAM_2D};
    if (stream.m_paMemory[RING - 1] == nullptr || apu::CreateVoice(stream.m_Voice, format) != apu::Result::SUCCESS) {
        std::printf("audio: no voice for %s\n", name.c_str());
        CloseStream(stream);
        return false;
    }
    stream.m_bVoiceMade = true;
    stream.m_Name = name;
    stream.m_bLoop = bLoop;
    uint32_t u32Block = BLOCK_BYTES * stream.m_Info.m_u16Channels;
    stream.m_u32Position = stream.m_Info.m_u32DataBytes > 0 ? u32StartBytes % stream.m_Info.m_u32DataBytes / u32Block * u32Block : 0;
    stream.m_u64PlayedBytes = stream.m_u32Position;
    stream.m_PlayedAt = SDL_GetTicksNS();
    stream.m_bEnded = false;
    stream.m_Played = 0;
    stream.m_iFillIndex = stream.m_iQueueIndex = stream.m_iPlayIndex = 0;
    for (auto &state : stream.m_aStates)
        state = FREE;
    for (int i = 0; i < RING; i++)
        Fill(stream, i);
    for (int i = 0; i < 2; i++) {
        static_cast<void>(apu::QueueBuffer(stream.m_Voice, stream.m_aBuffers[i]));
        stream.m_aStates[i] = QUEUED;
    }
    stream.m_iQueueIndex = 2;
    stream.m_iFillIndex = 0;  // all filled; the next to refill is the first to play
    apu::SetBufferCallback(stream.m_Voice, OnBufferPlayed, &stream);
    static_cast<void>(apu::SetMasterGain(stream.m_Voice, 0));
    static_cast<void>(apu::StartVoice(stream.m_Voice));
    stream.m_bActive = true;
    stream.m_bStopWhenSilent = false;
    return true;
}

// The stream's housekeeping: buffers played become free, free ones are read again, filled ones are queued, and a
// voice that ran dry (the disc was slow) starts again. It never waits for the disc: the sounds would wait with it. True
// when the stream is about to run out and could not read.
bool Service(Stream &stream)
{
    if (!stream.m_bActive)
        return false;
    for (; stream.m_Played > 0; stream.m_Played--) {
        stream.m_u64PlayedBytes += stream.m_aSizes[stream.m_iPlayIndex];
        stream.m_PlayedAt = SDL_GetTicksNS();
        stream.m_aStates[stream.m_iPlayIndex] = FREE;
        stream.m_iPlayIndex = (stream.m_iPlayIndex + 1) % RING;
    }
    int iQueued = 0, iReady = 0;
    for (auto state : stream.m_aStates) {
        iQueued += state == QUEUED;
        iReady += state != FREE;
    }
    bool bDry = false;
    if (stream.m_aStates[stream.m_iFillIndex] == FREE && !stream.m_bEnded) {
        if (SDL_TryLockMutex(g_pDisc)) {
            Fill(stream, stream.m_iFillIndex);
            SDL_UnlockMutex(g_pDisc);
            stream.m_iFillIndex = (stream.m_iFillIndex + 1) % RING;
        } else {
            bDry = iReady <= 3;  // about 1.4 to 2 s left
        }
    }
    while (iQueued < 2 && stream.m_aStates[stream.m_iQueueIndex] == FILLED) {
        if (apu::QueueBuffer(stream.m_Voice, stream.m_aBuffers[stream.m_iQueueIndex]) != apu::Result::SUCCESS)
            break;
        stream.m_aStates[stream.m_iQueueIndex] = QUEUED;
        stream.m_iQueueIndex = (stream.m_iQueueIndex + 1) % RING;
        iQueued++;
    }
    if (iQueued == 0 && stream.m_bEnded) {  // a jingle that has played out
        CloseStream(stream);
        return false;
    }
    if (iQueued > 0 && apu::GetVoiceState(stream.m_Voice) == apu::VoiceState::STOPPED)
        static_cast<void>(apu::StartVoice(stream.m_Voice));
    return bDry;
}

void Fade(Stream &stream, float flSeconds)
{
    if (!stream.m_bActive)
        return;
    if (stream.m_flGain != stream.m_flTarget) {
        float flStep = stream.m_flRate * flSeconds;
        stream.m_flGain = stream.m_flGain < stream.m_flTarget ? std::min(stream.m_flTarget, stream.m_flGain + flStep) : std::max(stream.m_flTarget, stream.m_flGain - flStep);
    }
    if (stream.m_bStopWhenSilent && stream.m_flGain <= 0) {
        CloseStream(stream);
        return;
    }
    static_cast<void>(apu::SetMasterGain(stream.m_Voice, stream.m_flGain * g_flVolume * MUSIC_GAIN * settings::MusicGain()));
}

void FadeTo(Stream &stream, float flTarget, float flSeconds)
{
    stream.m_flTarget = flTarget;
    stream.m_flRate = flSeconds > 0 ? std::fabs(flTarget - stream.m_flGain) / flSeconds : 1e9f;
}

int g_aVoiceSlot[POOL_VOICES];        // the slot each of the pool's voices last played from, -1 none
const LoadedSound *g_paVoiceOwner[POOL_VOICES] = {};  // the sound each voice last played: a sound's own voice may be another's by now
std::string g_Notes;                 // under the mutex: the last sounds lost or cut short (Describe)

std::string g_aVoiceName[POOL_VOICES];  // what each voice was given and has not been seen to finish ("" none)
Uint64 g_aVoiceAt[POOL_VOICES];         // when, and how long it lasts
float g_aVoiceSeconds[POOL_VOICES];

// The sound log: what was late, cut short or lost, and the long frames. In the debug and test builds it goes to sound_log.txt
// beside the program, written while nothing waits for the disc (a disc image cannot be written to: then only to the debug output).
std::string g_LogText;  // under the mutex: lines not yet written
Uint64 g_LogWritten = 0;
bool g_bLogStarted = false, g_bLogFailed = false;

void Log(const char *pszFormat, ...)
{
    char szLine[512];
    int iAt = std::snprintf(szLine, sizeof szLine, "%8.2f  ", static_cast<double>(SDL_GetTicksNS()) / 1e9);
    va_list list;
    va_start(list, pszFormat);
    std::vsnprintf(szLine + iAt, sizeof szLine - static_cast<size_t>(iAt), pszFormat, list);
    va_end(list);
    std::printf("sound: %s\n", szLine);
#if defined(_DEBUG) || defined(TITLE_TEST)
    SDL_LockMutex(g_pMutex);
    if (!g_bLogFailed && g_LogText.size() < 8192)
        g_LogText += std::string(szLine) + "\r\n";
    SDL_UnlockMutex(g_pMutex);
#endif
}

// With the disc held.
void WriteLog()
{
    constexpr Sint64 LARGEST = 256 * 1024;
    std::string text;
    SDL_LockMutex(g_pMutex);
    text.swap(g_LogText);
    SDL_UnlockMutex(g_pMutex);
    g_LogWritten = SDL_GetTicksNS();
    const char *pszBase = SDL_GetBasePath();
    std::string path = std::string(pszBase != nullptr ? pszBase : "") + "sound_log.txt";
    SDL_IOStream *pFile = SDL_IOFromFile(path.c_str(), "ab");
    if (pFile != nullptr && !g_bLogStarted && SDL_GetIOSize(pFile) > LARGEST) {
        SDL_CloseIO(pFile);
        pFile = SDL_IOFromFile(path.c_str(), "wb");
    }
    if (pFile == nullptr) {
        g_bLogFailed = true;
        std::printf("sound: %s cannot be written\n", path.c_str());
        return;
    }
    if (!g_bLogStarted)
        text = "--- started, seconds since the program began ---\r\n" + text;
    g_bLogStarted = true;
    SDL_WriteIO(pFile, text.data(), text.size());
    SDL_CloseIO(pFile);
}

float SecondsSince(Uint64 then) { return static_cast<float>(SDL_GetTicksNS() - then) / 1e9f; }

void Note(const std::string &what)
{
    SDL_LockMutex(g_pMutex);
    g_Notes = (g_Notes + what + "; ");
    if (g_Notes.size() > 90)
        g_Notes.erase(0, g_Notes.size() - 90);
    SDL_UnlockMutex(g_pMutex);
}

// Whether the sound's voice still sounds (STOPPING too: its memory is read until it is STOPPED).
bool Sounding(const LoadedSound &sound)
{
    if (sound.m_u32VoiceNumber == apu::NO_POOL_VOICE || g_pPool == nullptr)
        return false;
    apu::Voice *pVoice = apu::GetPoolVoice(g_pPool, sound.m_u32VoiceNumber);
    return pVoice != nullptr && g_paVoiceOwner[sound.m_u32VoiceNumber] == &sound && apu::GetVoiceState(*pVoice) != apu::VoiceState::STOPPED;
}

// Whether any voice still reads the slot. A sound only remembers the last voice it was played on, an earlier one may go on
// (the same line twice): writing over the slot then plays noise.
bool SlotSounding(int iSlot)
{
    for (uint32_t i = 0; i < POOL_VOICES; i++)
        if (g_aVoiceSlot[i] == iSlot)
            if (apu::Voice *pVoice = apu::GetPoolVoice(g_pPool, i); pVoice != nullptr && apu::GetVoiceState(*pVoice) != apu::VoiceState::STOPPED)
                return true;
    return false;
}

// A slot for a sound of so many bytes: of the smallest it fits that are free, the one used longest ago; with none free the
// one that began longest ago is stopped for it (a new line matters more than the end of an old sound). -1: none fits.
int FreeSlot(size_t nBytes)
{
    int iBest = -1;
    bool bBestSounding = false;
    for (int i = 0; i < SLOT_COUNT; i++) {
        if (g_aSlots[i].m_pMemory == nullptr || g_aSlots[i].m_nCapacity < nBytes)
            continue;
        bool bSounding = SlotSounding(i);
        if (iBest >= 0 && bSounding != bBestSounding) {
            if (bSounding)
                continue;
            iBest = -1;  // a free one beats any that sounds
        }
        bBestSounding = bSounding;
        if (iBest < 0 || g_aSlots[i].m_nCapacity < g_aSlots[iBest].m_nCapacity ||
            (g_aSlots[i].m_nCapacity == g_aSlots[iBest].m_nCapacity && g_aSlots[i].m_Used < g_aSlots[iBest].m_Used))
            iBest = i;
    }
    if (iBest < 0 || !bBestSounding)
        return iBest;
    for (uint32_t i = 0; i < POOL_VOICES; i++)
        if (g_aVoiceSlot[i] == iBest) {
            if (apu::Voice *pVoice = apu::GetPoolVoice(g_pPool, i); pVoice != nullptr && apu::StopVoiceAndWait(*pVoice) != apu::Result::SUCCESS)
                return -1;
            if (!g_aVoiceName[i].empty())
                Log("CUT   %s after %.2f of %.2f s: its memory was needed", g_aVoiceName[i].c_str(), SecondsSince(g_aVoiceAt[i]), g_aVoiceSeconds[i]);
            g_aVoiceName[i].clear();
        }
    Note("cut " + g_aSlots[iBest].m_Owner);
    return iBest;
}

// Whether the sound can be played without reading it.
bool InMemory(const std::string &name)
{
    auto found = g_Sounds.find(name);
    return found != g_Sounds.end() && (found->second.m_pMemory != nullptr || (found->second.m_iSlot >= 0 && g_aSlots[found->second.m_iSlot].m_Owner == name));
}

// With the disc held, unless InMemory. shortOnly: only a sound that stays in memory once read.
LoadedSound *LoadSound(const std::string &name, bool shortOnly = false)
{
    LoadedSound &loaded = g_Sounds[name];
    if (loaded.m_pMemory != nullptr)
        return &loaded;  // a short sound, read once
    if (loaded.m_iSlot >= 0 && g_aSlots[loaded.m_iSlot].m_Owner == name) {
        g_aSlots[loaded.m_iSlot].m_Used = SDL_GetTicksNS();
        return &loaded;  // a long one still in its slot
    }
    std::string path = DataPath("sound", name.c_str());
    SDL_IOStream *pFile = SDL_IOFromFile(path.c_str(), "rb");
    WavInfo info;
    bool bOk = false;
    if (pFile != nullptr && ReadWavInfo(pFile, info)) {
        apu::Format format{info.m_u32Rate, static_cast<uint8_t>(info.m_u16Channels), 0, apu::Codec::ADPCM, apu::VoiceType::STATIC_2D};
        loaded.m_flSeconds = static_cast<float>(info.m_u32DataBytes / (BLOCK_BYTES * info.m_u16Channels)) * 64.0f / static_cast<float>(info.m_u32Rate);
        if (shortOnly && info.m_u32DataBytes > KEEP_BYTES) {
            SDL_CloseIO(pFile);
            return nullptr;
        }
        if (info.m_u32DataBytes <= KEEP_BYTES) {
            loaded.m_pMemory = memory::AllocateContiguous(info.m_u32DataBytes, memory::CacheMode::WRITE_COMBINED);
            bOk = loaded.m_pMemory != nullptr && SDL_SeekIO(pFile, info.m_u32DataOffset, SDL_IO_SEEK_SET) >= 0 &&
                 SDL_ReadIO(pFile, loaded.m_pMemory, info.m_u32DataBytes) == info.m_u32DataBytes;
            if (!bOk && loaded.m_pMemory != nullptr) {
                memory::FreeContiguous(loaded.m_pMemory);  // never played: no voice has it
                loaded.m_pMemory = nullptr;
            }
            loaded.m_Own = apu::Sound{{loaded.m_pMemory, info.m_u32DataBytes}, format};
            loaded.m_pSound = bOk ? &loaded.m_Own : nullptr;
        } else if (info.m_u32DataBytes <= SLOT_BYTES) {
            int iSlot = FreeSlot(info.m_u32DataBytes);
            if (iSlot >= 0) {
                // The slot's last sound loses it; its apu::Sound stays for any voice that still has it mapped.
                auto previous = g_Sounds.find(g_aSlots[iSlot].m_Owner);
                if (previous != g_Sounds.end() && previous->second.m_iSlot == iSlot) {
                    previous->second.m_iSlot = -1;
                    previous->second.m_pSound = nullptr;
                }
                g_aSlots[iSlot].m_Owner = name;
                g_aSlots[iSlot].m_Used = SDL_GetTicksNS();
                bOk = SDL_SeekIO(pFile, info.m_u32DataOffset, SDL_IO_SEEK_SET) >= 0 &&
                     SDL_ReadIO(pFile, g_aSlots[iSlot].m_pMemory, info.m_u32DataBytes) == info.m_u32DataBytes;
                std::string key = name + "@" + std::to_string(iSlot);
                auto made = g_SlotSounds.try_emplace(key, apu::Sound{{g_aSlots[iSlot].m_pMemory, info.m_u32DataBytes}, format});
                loaded.m_iSlot = iSlot;
                loaded.m_pSound = bOk ? &made.first->second : nullptr;
                if (!bOk)
                    g_aSlots[iSlot].m_Owner.clear();
            } else {
                std::printf("audio: no slot free for %s\n", name.c_str());
            }
        }
    }
    if (pFile != nullptr)
        SDL_CloseIO(pFile);
    if (!bOk) {
        Log("LOST  %s: did not load", name.c_str());
        Note("lost " + name);
    }
    return bOk ? &loaded : nullptr;
}

void Run(const Command &command)
{
    switch (command.m_Type) {
    case Command::MUSIC: {
        if (g_iCurrent >= 0 && g_aStreams[g_iCurrent].m_bActive && g_aStreams[g_iCurrent].m_Name == command.m_Name && !g_aStreams[g_iCurrent].m_bStopWhenSilent)
            return;
        if (g_iCurrent >= 0 && g_aStreams[g_iCurrent].m_bActive) {
            FadeTo(g_aStreams[g_iCurrent], 0, command.m_flB);
            g_aStreams[g_iCurrent].m_bStopWhenSilent = true;
        }
        uint32_t u32StartBytes = command.m_bKeepPlace && g_iCurrent >= 0 ? PlayingAt(g_aStreams[g_iCurrent]) : 0;
        int iNext = g_iCurrent == 0 ? 1 : 0;
        if (g_aStreams[iNext].m_bActive)
            CloseStream(g_aStreams[iNext]);  // a third song before the second faded: cut the oldest
        if (OpenStream(g_aStreams[iNext], command.m_Name, command.m_bLoop, u32StartBytes)) {
            g_aStreams[iNext].m_flGain = command.m_flA > 0 ? 0.0f : 1.0f;
            FadeTo(g_aStreams[iNext], 1, command.m_flA);
            g_iCurrent = iNext;
        }
        break;
    }
    case Command::STOP_MUSIC:
        if (g_iCurrent >= 0 && g_aStreams[g_iCurrent].m_bActive) {
            FadeTo(g_aStreams[g_iCurrent], 0, command.m_flA);
            g_aStreams[g_iCurrent].m_bStopWhenSilent = true;
        }
        break;
    case Command::VOLUME:
        g_flVolumeTarget = command.m_flA;
        g_flVolumeRate = command.m_flB > 0 ? std::fabs(g_flVolumeTarget - g_flVolume) / command.m_flB : 1e9f;
        break;
    case Command::STOP_SOUND: {
        auto found = g_Sounds.find(command.m_Name);
        if (found != g_Sounds.end() && found->second.m_u32VoiceNumber != apu::NO_POOL_VOICE && g_pPool != nullptr) {
            apu::Voice *pVoice = apu::GetPoolVoice(g_pPool, found->second.m_u32VoiceNumber);
            if (pVoice != nullptr && g_paVoiceOwner[found->second.m_u32VoiceNumber] == &found->second) {
                (void)apu::StopVoiceAndWait(*pVoice);
                g_aVoiceName[found->second.m_u32VoiceNumber].clear();  // stopped on purpose
            }
            found->second.m_u32VoiceNumber = apu::NO_POOL_VOICE;
        }
        break;
    }
    case Command::SOUND: {
        float flWaited = SecondsSince(command.m_Posted);
        if (LoadedSound *pSound = LoadSound(command.m_Name); pSound != nullptr && g_pPool != nullptr) {
            bool aSounding[POOL_VOICES];
            for (uint32_t i = 0; i < POOL_VOICES; i++) {
                apu::Voice *pVoice = apu::GetPoolVoice(g_pPool, i);
                aSounding[i] = pVoice != nullptr && apu::GetVoiceState(*pVoice) != apu::VoiceState::STOPPED;
            }
            uint32_t u32Number = apu::NO_POOL_VOICE;
            if (apu::PlaySound(g_pPool, *pSound->m_pSound, {.gain = command.m_flA}, &u32Number) == apu::Result::SUCCESS) {
                if (aSounding[u32Number]) {
                    Log("CUT   %s after %.2f of %.2f s: all %d voices sound", g_aVoiceName[u32Number].c_str(), SecondsSince(g_aVoiceAt[u32Number]),
                        g_aVoiceSeconds[u32Number], static_cast<int>(POOL_VOICES));
                    Note("cut " + g_aVoiceName[u32Number]);
                }
                pSound->m_u32VoiceNumber = u32Number;
                g_aVoiceSlot[u32Number] = pSound->m_iSlot;
                g_paVoiceOwner[u32Number] = pSound;
                g_aVoiceName[u32Number] = command.m_Name;
                g_aVoiceAt[u32Number] = SDL_GetTicksNS();
                g_aVoiceSeconds[u32Number] = pSound->m_flSeconds;
                if (settings::IsVoice(command.m_Name.c_str())) {
                    SDL_LockMutex(g_pMutex);
                    g_SpokenLine = command.m_Name;
                    g_SpokenAt = g_aVoiceAt[u32Number];
                    SDL_UnlockMutex(g_pMutex);
                }
                if (float flLate = SecondsSince(command.m_Posted); flLate >= LATE_SECONDS) {
                    Log("LATE  %s by %.0f ms: waited %.0f, read %.0f", command.m_Name.c_str(), flLate * 1000, flWaited * 1000, (flLate - flWaited) * 1000);
                    Note("late " + command.m_Name);
                }
            } else {
                Log("LOST  %s: no voice", command.m_Name.c_str());
                Note("no voice for " + command.m_Name);
            }
        }
        break;
    }
    case Command::PRELOAD:
        if (!InMemory(command.m_Name))
            (void)LoadSound(command.m_Name, true);
        break;
    case Command::PRELOAD_LINE:
        if (!InMemory(command.m_Name))
            (void)LoadSound(command.m_Name);
        break;
    }
}

// Voices that fell silent before their sound's end without being stopped here.
void WatchVoices()
{
    for (uint32_t i = 0; i < POOL_VOICES; i++) {
        if (g_aVoiceName[i].empty())
            continue;
        apu::Voice *pVoice = apu::GetPoolVoice(g_pPool, i);
        if (pVoice != nullptr && apu::GetVoiceState(*pVoice) != apu::VoiceState::STOPPED)
            continue;
        if (float flPlayed = SecondsSince(g_aVoiceAt[i]); flPlayed < g_aVoiceSeconds[i] - 0.05f)
            Log("SHORT %s ended after %.2f of %.2f s", g_aVoiceName[i].c_str(), flPlayed, g_aVoiceSeconds[i]);
        g_aVoiceName[i].clear();
    }
}

int Main(void *)
{
    CRASH_GUARD_HERE;
    Uint64 last = SDL_GetTicksNS();
    std::deque<Command> waiting;        // orders that read the disc, in their order
    std::deque<Command> ahead;          // short sounds to have in memory before they are played: when nothing else reads
    std::vector<std::string> taken;     // sounds played (or given up) in this pass
    while (!g_Quit) {
        std::vector<Command> orders;
        SDL_LockMutex(g_pMutex);
        orders.swap(g_Commands);
        SDL_UnlockMutex(g_pMutex);
        // What needs no reading is done at once: it must not wait for a picture or a long line.
        for (Command &order : orders) {
            auto same = [&order](const Command &other) { return other.m_Type == Command::SOUND && other.m_Name == order.m_Name; };
            switch (order.m_Type) {
            case Command::STOP_SOUND:
                for (auto it = waiting.begin(); it != waiting.end();)
                    if (same(*it)) {
                        taken.push_back(it->m_Name);
                        it = waiting.erase(it);
                    } else {
                        ++it;
                    }
                Run(order);
                break;
            case Command::VOLUME:
                Run(order);
                break;
            case Command::SOUND:
                if (InMemory(order.m_Name) && std::none_of(waiting.begin(), waiting.end(), same)) {
                    Run(order);
                    taken.push_back(order.m_Name);
                } else {
                    waiting.push_back(std::move(order));
                }
                break;
            case Command::PRELOAD:
            case Command::PRELOAD_LINE:
                ahead.push_back(std::move(order));
                break;
            default:
                waiting.push_back(std::move(order));
                break;
            }
        }
        if (!waiting.empty()) {  // one at a time: the next pass plays what came meanwhile
            g_DiscWanted = true;
            if (SDL_TryLockMutex(g_pDisc)) {
                Run(waiting.front());
                SDL_UnlockMutex(g_pDisc);
                if (waiting.front().m_Type == Command::SOUND)
                    taken.push_back(waiting.front().m_Name);
                waiting.pop_front();
            }
        } else if (!ahead.empty()) {
            if (SDL_TryLockMutex(g_pDisc)) {
                Run(ahead.front());
                SDL_UnlockMutex(g_pDisc);
                ahead.pop_front();
            }
        } else if (!g_bLogFailed && SecondsSince(g_LogWritten) > 3) {
            SDL_LockMutex(g_pMutex);
            bool bAny = !g_LogText.empty();
            SDL_UnlockMutex(g_pMutex);
            if (bAny && SDL_TryLockMutex(g_pDisc)) {
                WriteLog();
                SDL_UnlockMutex(g_pDisc);
            }
        }
        WatchVoices();
        Uint64 now = SDL_GetTicksNS();
        float flSeconds = static_cast<float>(now - last) / 1e9f;
        last = now;
        if (g_flVolume != g_flVolumeTarget) {
            float flStep = g_flVolumeRate * flSeconds;
            g_flVolume = g_flVolume < g_flVolumeTarget ? std::min(g_flVolumeTarget, g_flVolume + flStep) : std::max(g_flVolumeTarget, g_flVolume - flStep);
        }
        bool bDry = false;
        for (Stream &stream : g_aStreams) {
            bDry |= Service(stream);
            Fade(stream, flSeconds);
        }
        g_DiscWanted = bDry || !waiting.empty();
        SDL_LockMutex(g_pMutex);
        for (const std::string &name : taken)
            if (--g_PendingSounds[name] <= 0)
                g_PendingSounds.erase(name);
        taken.clear();
        for (auto it = g_Sounds.begin(); it != g_Sounds.end();) {
            const std::string &name = it->first;
            LoadedSound &sound = it->second;
            g_PlayingSounds[name] = Sounding(sound) || g_PendingSounds.count(name) > 0;
            ++it;
        }
        SDL_UnlockMutex(g_pMutex);
        SDL_Delay(g_DiscWanted ? 1 : TICK_MS);
    }
    g_DiscWanted = false;
    for (Stream &stream : g_aStreams) {
        CloseStream(stream);
        for (auto &block : stream.m_paMemory) {
            memory::FreeContiguous(block);
            block = nullptr;
        }
    }
    return 0;
}

void Post(Command command)
{
    if (g_pMutex == nullptr)
        return;
    SDL_LockMutex(g_pMutex);
    g_Commands.push_back(std::move(command));
    SDL_UnlockMutex(g_pMutex);
}

// The AC97 outputs (PCM, S/PDIF) read their descriptor lists by physical address for as long as sound plays, and XODK
// keeps the lists in the program's own data, whose pages the kernel may move to other memory when it needs a contiguous
// block and little is free: the outputs would then read whatever came to the old page, and play it as loud noise. A
// locked page is not moved.
void LockOutputLists(bool bLock)
{
    for (uintptr_t address : {uintptr_t{0xFEC00110}, uintptr_t{0xFEC00170}})
        if (uint32_t u32List = *reinterpret_cast<volatile uint32_t *>(address); u32List != 0)
            MmLockUnlockPhysicalPage(u32List, bLock ? 0 : 1);
}

} // namespace

bool Start()
{
    apu::Result started = apu::Initialize();
    if (started != apu::Result::SUCCESS) {
        std::printf("audio: the APU did not start: %s\n", apu::DescribeResult(started));
        return false;
    }
    LockOutputLists(true);
    g_pPool = apu::CreateVoicePool(POOL_VOICES, apu::WhenPoolFull::STOP_OLDEST);
    std::fill(std::begin(g_aVoiceSlot), std::end(g_aVoiceSlot), -1);
    for (int i = 0; i < SLOT_COUNT; i++) {
        g_aSlots[i].m_nCapacity = i < MIDDLE_SLOTS ? MIDDLE_BYTES : SLOT_BYTES;
        g_aSlots[i].m_pMemory = memory::AllocateContiguous(g_aSlots[i].m_nCapacity, memory::CacheMode::WRITE_COMBINED);
    }
    g_pMutex = SDL_CreateMutex();
    g_pDisc = SDL_CreateMutex();
    g_pThread = SDL_CreateThread(Main, "audio", nullptr);
    return g_pThread != nullptr;
}

void Stop()
{
    if (g_pThread != nullptr) {
        g_Quit = true;
        SDL_WaitThread(g_pThread, nullptr);
        g_pThread = nullptr;
    }
    if (g_pPool != nullptr)
        apu::DestroyVoicePool(g_pPool);
    g_pPool = nullptr;
    // The pool is gone (DestroyVoice gave every buffer back): the memory can go.
    for (auto &[name, sound] : g_Sounds)
        memory::FreeContiguous(sound.m_pMemory);
    g_Sounds.clear();
    g_SlotSounds.clear();
    for (Slot &slot : g_aSlots) {
        memory::FreeContiguous(slot.m_pMemory);
        slot = Slot{};
    }
    LockOutputLists(false);
    apu::Shutdown();
}

void PlayMusic(const char *pszName, float flFadeIn, float flFadeOut, bool bLoop, bool bKeepPlace)
{
    Post({Command::MUSIC, pszName, flFadeIn, flFadeOut, bLoop, bKeepPlace});
}

void StopMusic(float flFadeOut)
{
    Post({Command::STOP_MUSIC, "", flFadeOut});
}

void SetMusicVolume(float flLevel, float flSeconds)
{
    Post({Command::VOLUME, "", flLevel, flSeconds});
}

void StopSound(const char *pszName)
{
    Post({Command::STOP_SOUND, pszName, 0});
}

void PlaySound(const char *pszName, float flGain)
{
    if (g_pMutex == nullptr)
        return;
    Command command{Command::SOUND, pszName, flGain * settings::SoundGain(pszName)};
    command.m_Posted = SDL_GetTicksNS();
    SDL_LockMutex(g_pMutex);  // both at once: the thread takes the order and the count together
    g_Commands.push_back(std::move(command));
    g_PendingSounds[pszName]++;
    SDL_UnlockMutex(g_pMutex);
}

void Preload(const char *pszName)
{
    Post({Command::PRELOAD, pszName});
}

void PreloadLine(const char *pszName)
{
    Post({Command::PRELOAD_LINE, pszName});
}

void FrameTook(float flSeconds)
{
    g_MainThread = SDL_GetCurrentThreadID();
    if (g_pMutex != nullptr && flSeconds >= 0.1f)
        Log("FRAME of %.0f ms (the disc: %d reads held %.0f ms, waited %.0f ms; pictures: %d loaded, %d of them read here, %.0f ms)", flSeconds * 1000, g_iDiscReads,
            static_cast<double>(g_DiscHeldNs) / 1e6, static_cast<double>(g_DiscWaitedNs) / 1e6, g_iLoadsAhead + g_iLoadsHere, g_iLoadsHere, static_cast<double>(g_flLoadMs));
    g_DiscHeldNs = g_DiscWaitedNs = 0;
    g_iDiscReads = g_iLoadsAhead = g_iLoadsHere = 0;
    g_flLoadMs = 0;
}

void NoteLoad(const char *pszName, size_t nBytes, bool bReadAhead, float flMilliseconds)
{
    g_iLoadsAhead += bReadAhead ? 1 : 0;
    g_iLoadsHere += bReadAhead ? 0 : 1;
    g_flLoadMs += flMilliseconds;
    if (g_pMutex != nullptr && !bReadAhead && flMilliseconds >= 30)
        Log("LOAD  %s: %zu KB took %.0f ms on the main thread (read there, not ahead; the GPU wait and the upload included)", pszName, nBytes / 1024, static_cast<double>(flMilliseconds));
}

void NoteTrouble(const std::string &what)
{
    std::printf("%s\n", what.c_str());
    if (g_pMutex != nullptr)
        Log("TROUBLE %s", what.c_str());
}

void NoteState(const char *pszWhat, unsigned uFreeKb, unsigned uGpuKb, unsigned uGpuReservedKb, unsigned uGpuLargestKb, const char *pszFrames)
{
    if (g_pMutex != nullptr)
        Log("STATE %s: %u KB free, the GPU's %u KB (%u KB reserved, the largest free block %u KB)%s%s", pszWhat, uFreeKb, uGpuKb, uGpuReservedKb, uGpuLargestKb,
            pszFrames[0] != 0 ? "; " : "", pszFrames);
}

void LockDisc()
{
    if (g_pDisc == nullptr)
        return;
    SDL_ThreadID self = SDL_GetCurrentThreadID();
    Uint64 asked = self == g_MainThread ? SDL_GetTicksNS() : 0;
    // A sound that waits to be read goes first, or pictures loading one after another would keep it waiting.
    // Not for long: whatever happens to the sound, the picture is read.
    if (g_DiscOwner != self)
        for (int i = 0; i < 250 && g_DiscWanted; i++)
            SDL_Delay(1);
    SDL_LockMutex(g_pDisc);
    g_DiscOwner = self;
    if (g_iDiscDepth++ == 0 && asked != 0) {
        g_DiscHeldSince = SDL_GetTicksNS();
        g_DiscWaitedNs += g_DiscHeldSince - asked;
    }
}

void UnlockDisc()
{
    if (g_pDisc == nullptr)
        return;
    if (--g_iDiscDepth == 0) {
        if (g_DiscOwner == g_MainThread && g_DiscHeldSince != 0) {
            g_DiscHeldNs += SDL_GetTicksNS() - g_DiscHeldSince;
            g_iDiscReads++;
            g_DiscHeldSince = 0;
        }
        g_DiscOwner = 0;
    }
    SDL_UnlockMutex(g_pDisc);
}

bool ReadInPieces(SDL_IOStream *pFile, void *pInto, size_t nCount)
{
    constexpr size_t PIECE = 32 * 1024;
    for (size_t nDone = 0; nDone < nCount; nDone += PIECE) {
        size_t nPiece = std::min(PIECE, nCount - nDone);
        DiscLock lock;
        if (SDL_ReadIO(pFile, static_cast<uint8_t *>(pInto) + nDone, nPiece) != nPiece)
            return false;
    }
    return true;
}

bool ReadAtInPieces(SDL_IOStream *pFile, uint64_t u64Offset, void *pInto, size_t nCount)
{
    constexpr size_t PIECE = 32 * 1024;
    if (nCount == 0) {
        DiscLock lock;
        return SDL_SeekIO(pFile, static_cast<Sint64>(u64Offset), SDL_IO_SEEK_SET) >= 0;
    }
    for (size_t nDone = 0; nDone < nCount; nDone += PIECE) {
        size_t nPiece = std::min(PIECE, nCount - nDone);
        DiscLock lock;
        if (SDL_SeekIO(pFile, static_cast<Sint64>(u64Offset + nDone), SDL_IO_SEEK_SET) < 0 || SDL_ReadIO(pFile, static_cast<uint8_t *>(pInto) + nDone, nPiece) != nPiece)
            return false;
    }
    return true;
}

std::string Describe()
{
    std::string text;
    if (g_pMutex == nullptr)
        return text;
    SDL_LockMutex(g_pMutex);
    for (const auto &[name, playing] : g_PlayingSounds)
        if (playing)
            text += name + " ";
    text += "\n" + g_Notes;
    SDL_UnlockMutex(g_pMutex);
    return text;
}

bool SoundPlaying(const char *pszName)
{
    if (g_pMutex == nullptr)
        return false;
    SDL_LockMutex(g_pMutex);
    auto found = g_PlayingSounds.find(pszName);
    bool bPlaying = (found != g_PlayingSounds.end() && found->second) || g_PendingSounds.count(pszName) > 0;
    SDL_UnlockMutex(g_pMutex);
    return bPlaying;
}

float Speaking(std::string &name)
{
    if (g_pMutex == nullptr)
        return -1;
    SDL_LockMutex(g_pMutex);
    auto found = g_PlayingSounds.find(g_SpokenLine);
    bool bPlaying = found != g_PlayingSounds.end() && found->second;
    float flSeconds = bPlaying ? SecondsSince(g_SpokenAt) : -1;
    if (bPlaying)
        name = g_SpokenLine;
    SDL_UnlockMutex(g_pMutex);
    return flSeconds;
}

} // namespace audio
