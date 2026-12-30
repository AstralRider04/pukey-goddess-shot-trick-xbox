// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// The game's music, jingles, sound effects and voice lines on the APU (tools/make_music.py makes them, XBox ADPCM):
// songs stream from the disc (data\music\<name>.wav) on two voices so one fades into the next, the rest play from
// memory (data\sound\<name>.wav, read once and kept). All of it runs on a thread of its own, so the music goes on while
// the main loop is busy (an area loading for seconds); these calls only leave it orders.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

struct SDL_IOStream;

namespace audio {

// Starts the APU and the audio thread. False (and silence) if the APU did not start.
bool Start();
void Stop();

// The BGM: plays the song (the game's @PlayBGM), fading it in over flFadeIn seconds while the one playing fades out over
// flFadeOut. The same song again does nothing. Jingles (ME) play once: bLoop false. bKeepPlace starts the song where the
// playing one is (the battle's tiers, bgm020-1/-2/-4, are one arrangement of the same length: the game moves between
// them as the drinkers get drunker without starting the song over).
void PlayMusic(const char *pszName, float flFadeIn = 0.0f, float flFadeOut = 1.0f, bool bLoop = true, bool bKeepPlace = false);
// Fades the BGM out and stops it (@StopBGM).
void StopMusic(float flFadeOut = 1.0f);
// The BGM's volume, 0 to 1, reached over seconds (@SetBGMVolume).
void SetMusicVolume(float flVolume, float flSeconds);

// A sound effect or voice line, from memory.
void PlaySound(const char *pszName, float flGain = 1.0f);
// Reads a short sound (32 KB or less) ahead of its first play, when nothing else needs the disc. It stays in memory.
void Preload(const char *pszName);
// Reads a voice line of any length ahead of its cue, the same way. Its memory is shared: say it within the next few lines.
void PreloadLine(const char *pszName);
// For the sound log (sound_log.txt beside the program, in debug builds): a frame that took so long, as the sounds asked for in
// it were late too.
void FrameTook(float flSeconds);
// A picture the main thread loaded (bReadAhead: its bytes were read by the thread, else it read them) and the time that took: the log's slow
// frames say how many, and one the main thread read itself that took 30 ms or more is a line of its own.
void NoteLoad(const char *pszName, size_t nBytes, bool bReadAhead, float flMilliseconds);
void NoteTrouble(const std::string &what);  // a line of the log: what did not load, and why
void NoteState(const char *pszWhat, unsigned uFreeKb, unsigned uGpuKb, unsigned uGpuReservedKb, unsigned uGpuLargestKb, const char *pszFrames);  // a line of the log: how things stand, and how the last frames ran (debug builds, every 30 s)
// Stops the sound if it still plays (her line when a choice is made).
void StopSound(const char *pszName);
// Whether a sound started with PlaySound(pszName) still plays (for waiting on a voice line).
bool SoundPlaying(const char *pszName);
// The voice line that sounds now and the seconds since it began; -1: none.
float Speaking(std::string &name);
// For the test builds' overlay: the sounds playing, then the last that were lost or cut short.
std::string Describe();

// The disc, one thread at a time: the audio thread holds it while it reads, and the title takes it around its own reads
// that happen while sound plays (the event's pictures). Two threads reading at once hung the title on xemu. LockDisc lets a
// sound that waits to be read go first: take it for one picture at a time.
void LockDisc();
void UnlockDisc();
// Reads nCount bytes from the file's position in pieces of 32 KB, the disc let go between them, so that a sound waiting for it is served
// after one piece and not after a whole picture. The file is the caller's alone (its position is not kept between the pieces).
bool ReadInPieces(SDL_IOStream *pFile, void *pInto, size_t nCount);
// Reads nCount bytes at an offset the same way, for a file other threads read too: each piece seeks for itself.
bool ReadAtInPieces(SDL_IOStream *pFile, uint64_t u64Offset, void *pInto, size_t nCount);
struct DiscLock {
    DiscLock() { LockDisc(); }
    ~DiscLock() { UnlockDisc(); }
    DiscLock(const DiscLock &) = delete;
    DiscLock &operator=(const DiscLock &) = delete;
};

} // namespace audio
