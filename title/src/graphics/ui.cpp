// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

#include <utility>
#include "graphics/ui.hpp"
#include "maths.hpp"
#include "graphics/screen.hpp"
#include "system/audio.hpp"

#include <GL/glext.h>
#include <SDL3/SDL.h>
#include <cmath>
#include <cstring>

namespace {

// Reads the pack from its file a piece at a time: Take's bytes last until the next Get or Take, so the pack is never in
// memory whole (the bar loads it after the scene, with little memory left).
struct Reader {
    SDL_IOStream *m_pFile = nullptr;
    std::vector<uint8_t> m_Buffer;
    bool m_bFailed = false;
    template <typename T> T Get()
    {
        T value{};
        audio::DiscLock lock;
        if (m_bFailed || SDL_ReadIO(m_pFile, &value, sizeof(T)) != sizeof(T))
            m_bFailed = true;
        return value;
    }
    const uint8_t *Take(size_t nCount)
    {
        if (m_bFailed)
            return nullptr;
        m_Buffer.resize(nCount);
        if (nCount > 0 && !audio::ReadInPieces(m_pFile, m_Buffer.data(), nCount)) {
            m_bFailed = true;
            return nullptr;
        }
        return m_Buffer.data();
    }
    std::string Name(size_t nCount)
    {
        const uint8_t *p = Take(nCount);
        if (p == nullptr)
            return {};
        return std::string(reinterpret_cast<const char *>(p), strnlen(reinterpret_cast<const char *>(p), nCount));
    }
};

SDL_IOStream *Open(const std::string &path)
{
    audio::DiscLock lock;
    return SDL_IOFromFile(path.c_str(), "rb");
}

void Close(SDL_IOStream *pFile)
{
    audio::DiscLock lock;
    SDL_CloseIO(pFile);
}

GLuint MakeTexture(GLenum filter)
{
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return texture;
}

// A DXT5 texture with its mipmaps: u32 level count, then each level's u32 size and blocks.
GLuint ReadDxt5(Reader &in, int iWidth, int iHeight)
{
    if (g_fnLoadTick != nullptr)
        g_fnLoadTick();
    uint32_t u32Levels = in.Get<uint32_t>();
    GLuint texture = MakeTexture(u32Levels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    for (uint32_t u32Level = 0; u32Level < u32Levels && !in.m_bFailed; u32Level++) {
        uint32_t u32Bytes = in.Get<uint32_t>();
        const uint8_t *pu8Data = in.Take(u32Bytes);
        if (pu8Data == nullptr)
            break;
        int w = std::max(iWidth >> u32Level, 4), h = std::max(iHeight >> u32Level, 4);
        glCompressedTexImage2D(GL_TEXTURE_2D, static_cast<GLint>(u32Level), GL_COMPRESSED_RGBA_S3TC_DXT5_EXT, w, h, 0,
                               static_cast<GLsizei>(u32Bytes), pu8Data);
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(u32Levels > 0 ? u32Levels - 1 : 0));
    return texture;
}

// Steps over a DXT5 texture ReadDxt5 would read.
void SkipDxt5(Reader &in)
{
    uint32_t u32Levels = in.Get<uint32_t>();
    for (uint32_t u32Level = 0; u32Level < u32Levels && !in.m_bFailed; u32Level++) {
        uint32_t u32Bytes = in.Get<uint32_t>();
        if (in.m_bFailed || SDL_SeekIO(in.m_pFile, u32Bytes, SDL_IO_SEEK_CUR) < 0)
            in.m_bFailed = true;
    }
}

// Femme's loop of the warning screen (tools/make_ui.py's boot_femme).
void ReadBootFemme(Reader &in, Ui &ui)
{
    uint32_t u32BootDrawings = in.Get<uint32_t>(), u32BootPictures = in.Get<uint32_t>();
    int iBootW = in.Get<uint16_t>(), iBootH = in.Get<uint16_t>();
    for (float &flValue : ui.m_aBootCrop)
        flValue = in.Get<float>();
    ui.m_aBootUv[0] = in.Get<float>();
    ui.m_aBootUv[1] = in.Get<float>();
    if (const uint8_t *pu8Order = in.Take(u32BootPictures); pu8Order != nullptr)
        ui.m_BootOrder.assign(pu8Order, pu8Order + u32BootPictures);
    for (uint32_t i = 0; i < u32BootDrawings && !in.m_bFailed; i++)
        ui.m_Boot.push_back(ReadDxt5(in, iBootW, iBootH));
    for (uint8_t &u8Drawing : ui.m_BootOrder)
        if (u8Drawing >= ui.m_Boot.size())
            u8Drawing = 0;
}

// The next code point of a UTF-8 string, from nAt (moved past it).
uint32_t NextCodePoint(const std::string &text, size_t &nAt)
{
    auto byte = [&](size_t i) { return i < text.size() ? static_cast<uint8_t>(text[i]) : 0u; };
    uint32_t c = byte(nAt);
    if (c < 0x80) {
        nAt += 1;
        return c;
    }
    if ((c & 0xE0) == 0xC0) {
        uint32_t u32Code = ((c & 0x1F) << 6) | (byte(nAt + 1) & 0x3F);
        nAt += 2;
        return u32Code;
    }
    if ((c & 0xF0) == 0xE0) {
        uint32_t u32Code = ((c & 0x0F) << 12) | ((byte(nAt + 1) & 0x3F) << 6) | (byte(nAt + 2) & 0x3F);
        nAt += 3;
        return u32Code;
    }
    uint32_t u32Code = ((c & 0x07) << 18) | ((byte(nAt + 1) & 0x3F) << 12) | ((byte(nAt + 2) & 0x3F) << 6) | (byte(nAt + 3) & 0x3F);
    nAt += 4;
    return u32Code;
}

void Quad(float flX0, float flY0, float flX1, float flY1, float flU0, float flV0, float flU1, float flV1)
{
    glTexCoord2f(flU0, flV0);
    glVertex2f(flX0, flY0);
    glTexCoord2f(flU1, flV0);
    glVertex2f(flX1, flY0);
    glTexCoord2f(flU1, flV1);
    glVertex2f(flX1, flY1);
    glTexCoord2f(flU0, flV1);
    glVertex2f(flX0, flY1);
}

} // namespace

void (*g_fnMemoryOverlay)() = nullptr;
void (*g_fnLoadTick)() = nullptr;

bool LoadUi(const std::string &path, Ui &ui, std::string &error, bool bLazyBarFemme)
{
    Reader in;
    in.m_pFile = Open(path);
    if (in.m_pFile == nullptr) {
        error = "no " + path;
        return false;
    }
    struct Closer {
        SDL_IOStream *m_pFile;
        bool m_bKeep = false;
        ~Closer()
        {
            if (!m_bKeep)
                Close(m_pFile);
        }
    } closer{in.m_pFile};
    if (in.Name(4) != "UIP1" || in.Get<uint32_t>() != 1) {
        error = "not a UI pack";
        return false;
    }
    ui.m_iAtlasWidth = in.Get<uint16_t>();
    ui.m_iAtlasHeight = in.Get<uint16_t>();
    uint32_t u32ImageCount = in.Get<uint32_t>();
    for (uint32_t i = 0; i < u32ImageCount && !in.m_bFailed; i++) {
        std::string name = in.Name(64);  // the texture's name (the choice buttons' run past 32)
        int x = in.Get<uint16_t>(), y = in.Get<uint16_t>(), w = in.Get<uint16_t>(), h = in.Get<uint16_t>();
        float flAw = static_cast<float>(ui.m_iAtlasWidth), flAh = static_cast<float>(ui.m_iAtlasHeight);
        ui.m_Images[name] = UiImage{x / flAw, y / flAh, (x + w) / flAw, (y + h) / flAh, w, h};
    }
    const uint8_t *pu8Pixels = in.Take(static_cast<size_t>(ui.m_iAtlasWidth) * ui.m_iAtlasHeight * 4);
    if (pu8Pixels != nullptr) {
        ui.m_Atlas = MakeTexture(GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, ui.m_iAtlasWidth, ui.m_iAtlasHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, pu8Pixels);
    }

    uint32_t u32FontCount = in.Get<uint32_t>();
    for (uint32_t f = 0; f < u32FontCount && !in.m_bFailed; f++) {
        if (g_fnLoadTick != nullptr)
            g_fnLoadTick();
        UiFont font;
        font.m_Name = in.Name(16);
        font.m_flPixels = in.Get<float>();
        font.m_flAscent = in.Get<float>();
        font.m_flDescent = in.Get<float>();
        font.m_flLineHeight = in.Get<float>();
        int w = in.Get<uint16_t>(), h = in.Get<uint16_t>();
        uint32_t u32GlyphCount = in.Get<uint32_t>(), u32KerningCount = in.Get<uint32_t>();
        for (uint32_t g = 0; g < u32GlyphCount && !in.m_bFailed; g++) {
            uint32_t u32Code = in.Get<uint32_t>();
            int x = in.Get<uint16_t>(), y = in.Get<uint16_t>(), iGw = in.Get<uint16_t>(), iGh = in.Get<uint16_t>();
            int iLeft = in.Get<int16_t>(), iTop = in.Get<int16_t>();
            float flAdvance = in.Get<float>();
            font.m_Glyphs[u32Code] = UiGlyph{static_cast<float>(x) / w, static_cast<float>(y) / h, static_cast<float>(x + iGw) / w,
                                        static_cast<float>(y + iGh) / h, iGw, iGh, iLeft, iTop, flAdvance};
        }
        for (uint32_t k = 0; k < u32KerningCount && !in.m_bFailed; k++) {
            uint32_t a = in.Get<uint32_t>(), b = in.Get<uint32_t>();
            font.m_Kerning[(static_cast<uint64_t>(a) << 32) | b] = in.Get<float>();
        }
        const uint8_t *pu8Alpha = in.Take(static_cast<size_t>(w) * h);
        if (pu8Alpha != nullptr) {
            font.m_Texture = MakeTexture(GL_LINEAR);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA8, w, h, 0, GL_ALPHA, GL_UNSIGNED_BYTE, pu8Alpha);
        }
        ui.m_Fonts.push_back(std::move(font));
    }

    uint32_t u32StringCount = in.Get<uint32_t>();
    for (uint32_t s = 0; s < u32StringCount && !in.m_bFailed; s++) {
        uint16_t u16KeyBytes = in.Get<uint16_t>(), u16TextBytes = in.Get<uint16_t>();
        std::string key = in.Name(u16KeyBytes);
        const uint8_t *pu8Text = in.Take(u16TextBytes);
        if (pu8Text != nullptr)
            ui.m_Strings[key] = std::string(reinterpret_cast<const char *>(pu8Text), u16TextBytes);
    }

    // Femme's standing picture and her talk loop: read now, or (bLazyBarFemme: the bar's) only noted, to be read by
    // LoadBarStanding / LoadBarTalk when they are drawn (walking, seated) and given back otherwise.
    ui.m_Path = path;
    ui.m_iStandW = in.Get<uint16_t>();
    ui.m_iStandH = in.Get<uint16_t>();
    ui.m_aStandingAt[0] = SDL_TellIO(in.m_pFile);
    if (bLazyBarFemme)
        SkipDxt5(in);
    else
        ui.m_Standing = ReadDxt5(in, ui.m_iStandW, ui.m_iStandH);
    ui.m_aStandingAt[1] = SDL_TellIO(in.m_pFile);
    SkipDxt5(in);
    uint32_t u32Frames = in.Get<uint32_t>();
    ui.m_flTalkSeconds = in.Get<float>();
    ui.m_iTalkW = in.Get<uint16_t>();
    ui.m_iTalkH = in.Get<uint16_t>();
    for (float &flValue : ui.m_aTalkCrop)
        flValue = in.Get<float>();
    ui.m_aTalkUv[0] = in.Get<float>();
    ui.m_aTalkUv[1] = in.Get<float>();
    ui.m_iTalkFrames = static_cast<int>(u32Frames);
    ui.m_i64TalkAt = SDL_TellIO(in.m_pFile);
    for (uint32_t i = 0; i < u32Frames && !in.m_bFailed; i++) {
        if (bLazyBarFemme)
            SkipDxt5(in);
        else
            ui.m_Talk.push_back(ReadDxt5(in, ui.m_iTalkW, ui.m_iTalkH));
    }
    ReadBootFemme(in, ui);
    uint32_t u32PictureCount = in.Get<uint32_t>();
    for (uint32_t i = 0; i < u32PictureCount && !in.m_bFailed; i++) {
        std::string name = in.Name(32);
        Ui::Picture picture;
        picture.m_iWidth = in.Get<uint16_t>();
        picture.m_iHeight = in.Get<uint16_t>();
        int iTextureWidth = in.Get<uint16_t>(), iTextureHeight = in.Get<uint16_t>();
        picture.m_Texture = ReadDxt5(in, iTextureWidth, iTextureHeight);
        ui.m_Pictures[name] = picture;
    }
    if (in.m_bFailed) {
        error = "the UI pack is cut short";
        return false;
    }
    if (glGetError() == GL_OUT_OF_MEMORY) {
        error = "out of memory";
        return false;
    }
    if (bLazyBarFemme) {
        closer.m_bKeep = true;  // the file stays open for LoadBarStanding / LoadBarTalk (closing and opening it while the music streams hung xemu)
        ui.m_pFile = in.m_pFile;
    }
    return true;
}

bool LoadBarStanding(Ui &ui, int iKind)
{
    if (ui.m_Standing != 0 && ui.m_iStandingKind == iKind)
        return true;
    FreeBarStanding(ui);
    if (ui.m_aStandingAt[iKind] < 0)
        return false;
    if (ui.m_pFile == nullptr)
        return false;
    Reader in;
    in.m_pFile = ui.m_pFile;
    {
        audio::DiscLock lock;  // (ui.m_pFile is read by this thread alone: the reads that follow take the disc a piece at a time, so a sound is not held up)
        if (SDL_SeekIO(in.m_pFile, ui.m_aStandingAt[iKind], SDL_IO_SEEK_SET) < 0)
            return false;
    }
    ui.m_Standing = ReadDxt5(in, ui.m_iStandW, ui.m_iStandH);
    ui.m_iStandingKind = iKind;
    return ui.m_Standing != 0;
}

void FreeBarStanding(Ui &ui)
{
    if (ui.m_Standing != 0 && ui.m_aStandingAt[0] >= 0)
        glDeleteTextures(1, &ui.m_Standing);
    if (ui.m_aStandingAt[0] >= 0)
        ui.m_Standing = 0;
}

bool LoadBarTalk(Ui &ui)
{
    if (!ui.m_Talk.empty())
        return true;
    if (ui.m_i64TalkAt < 0)
        return false;
    if (ui.m_pFile == nullptr)
        return false;
    Reader in;
    in.m_pFile = ui.m_pFile;
    {
        audio::DiscLock lock;
        if (SDL_SeekIO(in.m_pFile, ui.m_i64TalkAt, SDL_IO_SEEK_SET) < 0)
            return false;
    }
    for (int i = 0; i < ui.m_iTalkFrames && !in.m_bFailed; i++)
        ui.m_Talk.push_back(ReadDxt5(in, ui.m_iTalkW, ui.m_iTalkH));
    return !ui.m_Talk.empty();
}

void FreeBarTalk(Ui &ui)
{
    if (ui.m_i64TalkAt < 0)
        return;
    for (GLuint &texture : ui.m_Talk)
        glDeleteTextures(1, &texture);
    ui.m_Talk.clear();
}

void FreeUi(Ui &ui)
{
    auto drop = [](GLuint &texture) {
        if (texture != 0)
            glDeleteTextures(1, &texture);
        texture = 0;
    };
    drop(ui.m_Atlas);
    drop(ui.m_Standing);
    for (auto &font : ui.m_Fonts)
        drop(font.m_Texture);
    for (auto &texture : ui.m_Talk)
        drop(texture);
    FreeBootFemme(ui);
    FreeTitlePictures(ui);
    if (ui.m_pFile != nullptr) {
        Close(ui.m_pFile);
    }
    ui = Ui{};
}

void FreeTitlePictures(Ui &ui)
{
    for (auto &[name, picture] : ui.m_Pictures)
        if (picture.m_Texture != 0)
            glDeleteTextures(1, &picture.m_Texture);
    ui.m_Pictures.clear();
}

bool DrawPicture(const Ui &ui, const char *pszName, float x, float y, float flOpacity)
{
    auto found = ui.m_Pictures.find(pszName);
    if (found == ui.m_Pictures.end())
        return false;
    const Ui::Picture &picture = found->second;
    DrawTexture(picture.m_Texture, std::round(x), std::round(y), static_cast<float>(picture.m_iWidth), static_cast<float>(picture.m_iHeight), 1, 1,
                {1, 1, 1, flOpacity});
    return true;
}

bool LoadBootFemme(const std::string &path, Ui &ui)
{
    Reader in;
    in.m_pFile = Open(path);
    if (in.m_pFile == nullptr)
        return false;
    ReadBootFemme(in, ui);
    Close(in.m_pFile);
    if (in.m_bFailed)
        FreeBootFemme(ui);
    return !in.m_bFailed;
}

void FreeBootFemme(Ui &ui)
{
    for (auto &texture : ui.m_Boot)
        if (texture != 0)
            glDeleteTextures(1, &texture);
    ui.m_Boot.clear();
    ui.m_BootOrder.clear();
}

void DrawBootFemme(const Ui &ui, float flSeconds, float x, float y, float flOpacity)
{
    if (ui.m_Boot.empty() || ui.m_BootOrder.empty())
        return;
    constexpr float RATE = 24.0f;
    int iPicture = static_cast<int>(flSeconds * RATE) % static_cast<int>(ui.m_BootOrder.size());
    float flLeft = U(x + ui.m_aBootCrop[0] * 960), flTop = U(y + ui.m_aBootCrop[1] * 540);
    float flWidth = U((ui.m_aBootCrop[2] - ui.m_aBootCrop[0]) * 960), flHeight = U((ui.m_aBootCrop[3] - ui.m_aBootCrop[1]) * 540);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);  // her drawings are keyed with the colour premultiplied
    DrawTexture(ui.m_Boot[ui.m_BootOrder[iPicture]], flLeft, flTop, flWidth, flHeight, ui.m_aBootUv[0], ui.m_aBootUv[1], {flOpacity, flOpacity, flOpacity, flOpacity});
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

const UiFont *FindFont(const Ui &ui, const char *pszName)
{
    for (const auto &font : ui.m_Fonts)
        if (font.m_Name == pszName)
            return &font;
    return ui.m_Fonts.empty() ? nullptr : &ui.m_Fonts[0];
}

const std::string &Text(const Ui &ui, const char *pszKey)
{
    static const std::string s_Missing = "?";
    auto found = ui.m_Strings.find(pszKey);
    return found != ui.m_Strings.end() ? found->second : s_Missing;
}

float g_flSideRoom = 0;

void FindScreenShape()
{
    bool bWide = SDL_GetBooleanProperty(SDL_GetDisplayProperties(SDL_GetPrimaryDisplay()), "XODK.display.widescreen", false);
#if defined(WIDE_TEST) || defined(HD)
    bWide = true;
#endif
    g_flSideRoom = bWide ? (480 * 16.0f / 9.0f - 640) / 2 : 0;
}

void ClipTo(float x, float y, float flWidth, float flHeight)
{
    float k = screen::WIDE / (640 + 2 * g_flSideRoom), flDown = screen::TALL / 480.0f;
    int iLeft = static_cast<int>(std::round((x + g_flSideRoom) * k)), iRight = static_cast<int>(std::round((x + flWidth + g_flSideRoom) * k));
    int iTop = static_cast<int>(std::round(y * flDown)), iBottom = static_cast<int>(std::round((y + flHeight) * flDown));
    glScissor(iLeft, screen::TALL - iBottom, iRight - iLeft, iBottom - iTop);
}

float ScreenFov(float flAcross)
{
    float flHalf = std::tan(flAcross * static_cast<float>(M_PI) / 360.0f);
    return 2 * std::atan(IsWidescreen() ? flHalf : flHalf * (9.0f / 16.0f) * (4.0f / 3.0f));
}

std::string DataPath(const std::string &file)
{
    const char *pszBase = SDL_GetBasePath();
    return (pszBase != nullptr ? pszBase : "") + ("data\\" + file);
}

std::string MoviePath(const char *pszName) { return DataPath(std::string("movies\\") + pszName + (IsWidescreen() ? "_w.mpg" : ".mpg")); }

float RowBaseline(const UiFont &font, float flTop, float flHeight) { return std::round(U(flTop + flHeight / 2) + HalfHeight(font)); }

void DrawPlainButton(const Ui &ui, const char *pszKey, float x, float y, float w, float h, bool bFocused, float flOpacity)
{
    DrawImage(ui, bFocused ? "Base_Button_Hovered_" : "Base_Button_Normal_", U(x), U(y), U(w), U(h), {1, 1, 1, flOpacity});
    if (const UiFont *pFont = FindFont(ui, "main24plain"))
        DrawText(*pFont, Text(ui, pszKey), U(x + w / 2), RowBaseline(*pFont, y, h - 4), Align::CENTRE,
                 bFocused ? Colour{1, 1, 1, flOpacity} : Colour{0x3F / 255.0f, 0x3F / 255.0f, 0x45 / 255.0f, flOpacity});
}

void DrawScreenFrame(GLuint texture, float flOpacity)
{
    if (!IsWidescreen()) {
        DrawTexture(texture, 0, 0, 640, 480, 1, 1, {1, 1, 1, flOpacity});
        return;
    }
    // The picture's 1440 columns are the PC's 0-400, 640-1280 and 1520-1920; the moulding between them is plain: from the last
    // column of one part to the first of the next (one texel of its 1024 across).
    constexpr float TEXEL = 0.5f / 1024;
    const float aAt[6] = {0, 400, 640, 1280, 1520, 1920}, u[4] = {0, 400.0f / 1440, 1040.0f / 1440, 1};
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, texture);
    glColor4f(1, 1, 1, flOpacity);
    glBegin(GL_QUADS);
    for (int i = 0; i < 5; i++) {
        float flX0 = U(aAt[i] - 240), flX1 = U(aAt[i + 1] - 240), flU0, flU1;
        if (i % 2 == 1) {
            float flSeam = u[(i + 1) / 2];
            flU0 = flSeam - TEXEL;
            flU1 = flSeam + TEXEL;
        } else {
            flU0 = u[i / 2] + (i > 0 ? TEXEL : 0);
            flU1 = u[i / 2 + 1] - (i < 4 ? TEXEL : 0);
        }
        Quad(flX0, 0, flX1, 480, flU0, 0, flU1, 1);
    }
    glEnd();
}

namespace {
// What is as wide as the 4:3 screen (dims, fades, films, belts) covers the wide one too.
void Widen(float &x, float &flWidth)
{
    if (std::fabs(x) < 0.01f && std::fabs(flWidth - 640) < 0.01f) {
        x = -g_flSideRoom;
        flWidth = 640 + 2 * g_flSideRoom;
    }
}
} // namespace

void Begin2D()
{
    glActiveTexture(GL_TEXTURE1);
    glDisable(GL_TEXTURE_2D);
    glActiveTexture(GL_TEXTURE0);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(-g_flSideRoom, 640 + g_flSideRoom, 480, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glMatrixMode(GL_TEXTURE);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glDisable(GL_ALPHA_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void DrawPostVignette(float intensity)
{
    // Unreal's post-process vignette (PostProcessCommon.ush): the 16:9 frame's position, -1 to 1 across, scaled into a
    // circle with the corners at sqrt(2) (y by 9/16, both by sqrt(2) / sqrt(1 + (9/16)^2)) and by the intensity; the scene times cos^4 of that angle,
    // 1 / (tan^2 + 1)^2. Here on a grid of corners, over the 4:3 middle of the frame or all of it. The alpha is multiplied by 0.
    constexpr int COLUMNS = 16, ROWS = 12, CORNERS = (COLUMNS + 1) * (ROWS + 1);
    constexpr float ASPECT = 9.0f / 16.0f;
    const float WIDE = IsWidescreen() ? 1 : (4.0f / 3.0f) / (16.0f / 9.0f);
    const float flScale = std::sqrt(2.0f) / std::sqrt(1.0f + ASPECT * ASPECT) * intensity;
    static float s_aPlaces[CORNERS][2], s_aLights[CORNERS][4], s_flMade = -1;
    static uint16_t s_aCells[COLUMNS * ROWS][4];
    if (s_flMade != intensity) {
        s_flMade = intensity;
        for (int iCorner = 0; iCorner < CORNERS; iCorner++) {
            const int iColumn = iCorner % (COLUMNS + 1), iRow = iCorner / (COLUMNS + 1);
            const float u = static_cast<float>(iColumn) / COLUMNS, v = static_cast<float>(iRow) / ROWS;
            const float x = (2 * u - 1) * WIDE * flScale, y = (2 * v - 1) * ASPECT * flScale, flTan2 = x * x + y * y;
            s_aPlaces[iCorner][0] = -g_flSideRoom + u * (640 + 2 * g_flSideRoom);
            s_aPlaces[iCorner][1] = v * 480;
            std::fill_n(s_aLights[iCorner], 3, 1.0f / ((flTan2 + 1) * (flTan2 + 1)));
            s_aLights[iCorner][3] = 0;
            if (iColumn < COLUMNS && iRow < ROWS) {
                const int aAround[4] = {iCorner, iCorner + 1, iCorner + COLUMNS + 2, iCorner + COLUMNS + 1};
                std::copy(aAround, aAround + 4, s_aCells[iRow * COLUMNS + iColumn]);
            }
        }
    }
    glDisable(GL_TEXTURE_2D);
    glBlendFunc(GL_ZERO, GL_SRC_COLOR);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(2, GL_FLOAT, 0, s_aPlaces);
    glColorPointer(4, GL_FLOAT, 0, s_aLights);
    glDrawRangeElements(GL_QUADS, 0, CORNERS - 1, COLUMNS * ROWS * 4, GL_UNSIGNED_SHORT, s_aCells);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(1, 1, 1, 1);
    glEnable(GL_TEXTURE_2D);
}

void End2D()
{
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glColor4f(1, 1, 1, 1);
}

void DrawImage(const Ui &ui, const char *pszName, float x, float y, float flWidth, float flHeight, Colour colour)
{
    auto found = ui.m_Images.find(pszName);
    if (found == ui.m_Images.end())
        return;
    const UiImage &image = found->second;
    Widen(x, flWidth);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, ui.m_Atlas);
    glColor4f(colour.m_flR, colour.m_flG, colour.m_flB, colour.m_flA);
    // Whole pixels where the size is the baked one: the atlas holds each image at the size it is drawn.
    float flX0 = std::round(x), flY0 = std::round(y);
    glBegin(GL_QUADS);
    Quad(flX0, flY0, flX0 + std::round(flWidth), flY0 + std::round(flHeight), image.m_flU0, image.m_flV0, image.m_flU1, image.m_flV1);
    glEnd();
}

void DrawImageFlipped(const Ui &ui, const char *pszName, float x, float y, float flWidth, float flHeight, Colour colour)
{
    auto found = ui.m_Images.find(pszName);
    if (found == ui.m_Images.end())
        return;
    const UiImage &image = found->second;
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, ui.m_Atlas);
    glColor4f(colour.m_flR, colour.m_flG, colour.m_flB, colour.m_flA);
    float flX0 = std::round(x), flY0 = std::round(y);
    glBegin(GL_QUADS);
    Quad(flX0, flY0, flX0 + std::round(flWidth), flY0 + std::round(flHeight), image.m_flU1, image.m_flV1, image.m_flU0, image.m_flV0);
    glEnd();
}

void DrawRectangle(float x, float y, float flWidth, float flHeight, Colour colour)
{
    Widen(x, flWidth);
    glDisable(GL_TEXTURE_2D);
    glColor4f(colour.m_flR, colour.m_flG, colour.m_flB, colour.m_flA);
    glBegin(GL_QUADS);
    glVertex2f(x, y);
    glVertex2f(x + flWidth, y);
    glVertex2f(x + flWidth, y + flHeight);
    glVertex2f(x, y + flHeight);
    glEnd();
}

int CountCharacters(const std::string &text)
{
    int iCount = 0;
    for (size_t nAt = 0; nAt < text.size(); iCount++)
        NextCodePoint(text, nAt);
    return iCount;
}

std::vector<std::string> SplitLines(const std::string &text)
{
    std::vector<std::string> lines;
    size_t nStart = 0;
    for (;;) {
        size_t nEnd = text.find('\n', nStart);
        lines.push_back(text.substr(nStart, nEnd == std::string::npos ? std::string::npos : nEnd - nStart));
        if (nEnd == std::string::npos)
            return lines;
        nStart = nEnd + 1;
    }
}

std::vector<std::string> WrapText(const UiFont &font, const std::string &text, float flWidth)
{
    std::vector<std::string> wrapped;
    for (const std::string &line : SplitLines(text)) {
        std::string current;
        size_t nStart = 0;
        while (nStart <= line.size()) {
            size_t nEnd = line.find(' ', nStart);
            std::string word = line.substr(nStart, nEnd == std::string::npos ? std::string::npos : nEnd - nStart);
            std::string tried = current.empty() ? word : current + " " + word;
            if (!current.empty() && MeasureText(font, tried) > flWidth) {
                wrapped.push_back(current);
                current = word;
            } else {
                current = tried;
            }
            if (nEnd == std::string::npos)
                break;
            nStart = nEnd + 1;
        }
        wrapped.push_back(current);
    }
    return wrapped;
}

std::vector<std::string> SpokenLines(const UiFont &font, const std::string &text, float flWidth)
{
    constexpr float STEP = 8;
    std::vector<std::string> rows;
    for (const std::string &line : SplitLines(text)) {
        std::vector<std::string> best = WrapText(font, line, flWidth);
        for (float flTried = flWidth - STEP; best.size() > 1 && flTried > 0; flTried -= STEP) {
            std::vector<std::string> narrower = WrapText(font, line, flTried);
            if (narrower.size() > best.size())
                break;
            best = std::move(narrower);
        }
        rows.insert(rows.end(), best.begin(), best.end());
    }
    return rows;
}

void DrawSpoken(const UiFont &font, const std::vector<std::string> &lines, float flTop, int iTyped, float flOpacity)
{
    float flWidest = 0;
    for (const std::string &line : lines)
        flWidest = std::max(flWidest, MeasureText(font, line));
    for (const std::string &line : lines) {
        const int iCount = CountCharacters(line), iShown = iTyped < 0 ? -1 : std::min(iTyped, iCount);
        if (iShown != 0)
            DrawText(font, line, 320 - flWidest / 2, std::round(flTop + font.m_flAscent), Align::LEFT, {1, 1, 1, flOpacity}, {0, 0, 0, 0.8f * flOpacity}, iShown, SPOKEN_SLANT);
        if (iTyped >= 0)
            iTyped = std::max(0, iTyped - iCount - 1);  // the line break counts as one
        flTop += font.m_flLineHeight;
    }
}

void DrawTexture(GLuint texture, float x, float y, float flWidth, float flHeight, float u, float v, Colour colour)
{
    Widen(x, flWidth);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, texture);
    glColor4f(colour.m_flR, colour.m_flG, colour.m_flB, colour.m_flA);
    glBegin(GL_QUADS);
    Quad(x, y, x + flWidth, y + flHeight, 0, 0, u, v);
    glEnd();
}

float MeasureText(const UiFont &font, const std::string &text, int characters)
{
    float flPen = 0;
    uint32_t u32Previous = 0;
    int iCount = 0;
    for (size_t nAt = 0; nAt < text.size() && (characters < 0 || iCount < characters); iCount++) {
        uint32_t u32Code = NextCodePoint(text, nAt);
        auto kern = font.m_Kerning.find((static_cast<uint64_t>(u32Previous) << 32) | u32Code);
        if (kern != font.m_Kerning.end())
            flPen += kern->second;
        auto glyph = font.m_Glyphs.find(u32Code);
        if (glyph != font.m_Glyphs.end())
            flPen += glyph->second.m_flAdvance;
        u32Previous = u32Code;
    }
    return flPen;
}

void DrawText(const UiFont &font, const std::string &text, float x, float flBaseline, Align align, Colour colour, Colour glow,
              int characters, float flSlant)
{
    float flWidth = MeasureText(font, text);  // placed by the whole line, so typing out does not move it
    float flStart = align == Align::LEFT ? x : align == Align::CENTRE ? x - flWidth / 2 : x - flWidth;
    flStart = std::round(flStart);
    flBaseline = std::round(flBaseline);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, font.m_Texture);
    for (int iPass = glow.m_flA > 0 ? 0 : 1; iPass < 2; iPass++) {
        const Colour &c = iPass == 0 ? glow : colour;
        glColor4f(c.m_flR, c.m_flG, c.m_flB, c.m_flA);
        float flOffset = iPass == 0 ? 0.5f : 0.0f;  // the glow is the atlas's lower half
        glBegin(GL_QUADS);
        float flPen = flStart;
        uint32_t u32Previous = 0;
        int iCount = 0;
        for (size_t nAt = 0; nAt < text.size() && (characters < 0 || iCount < characters); iCount++) {
            uint32_t u32Code = NextCodePoint(text, nAt);
            auto kern = font.m_Kerning.find((static_cast<uint64_t>(u32Previous) << 32) | u32Code);
            if (kern != font.m_Kerning.end())
                flPen += kern->second;
            u32Previous = u32Code;
            auto found = font.m_Glyphs.find(u32Code);
            if (found == font.m_Glyphs.end())
                continue;
            const UiGlyph &g = found->second;
            float flGx = std::round(flPen) + static_cast<float>(g.m_iLeft), flGy = flBaseline + static_cast<float>(g.m_iTop);
            float flRight = flGx + static_cast<float>(g.m_iWidth), flBottom = flGy + static_cast<float>(g.m_iHeight);
            float flHigh = flSlant * (flBaseline - flGy), flLow = flSlant * (flBaseline - flBottom);  // leaning to the right about the baseline
            glTexCoord2f(g.m_flU0, g.m_flV0 + flOffset);
            glVertex2f(flGx + flHigh, flGy);
            glTexCoord2f(g.m_flU1, g.m_flV0 + flOffset);
            glVertex2f(flRight + flHigh, flGy);
            glTexCoord2f(g.m_flU1, g.m_flV1 + flOffset);
            glVertex2f(flRight + flLow, flBottom);
            glTexCoord2f(g.m_flU0, g.m_flV1 + flOffset);
            glVertex2f(flGx + flLow, flBottom);
            flPen += g.m_flAdvance;
        }
        glEnd();
    }
}

void DrawFittedText(const UiFont &font, const std::string &text, float x, float flMiddle, float flWidth, Colour colour)
{
    float flWide = MeasureText(font, text), k = flWide > flWidth ? std::max(0.5f, flWidth / flWide) : 1, flHalf = (font.m_flAscent - font.m_flDescent) / 2;
    if (k == 1) {
        DrawText(font, text, x, std::round(flMiddle + flHalf), Align::CENTRE, colour);
        return;
    }
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glTranslatef(x, flMiddle + flHalf * k, 0);
    glScalef(k, k, 1);
    DrawText(font, text, 0, 0, Align::CENTRE, colour);
    glPopMatrix();
}

// A question (leaving, overwriting the save): the screen dimmed (ChoiceDialogDim, black at 90%), its text, its last line
// just over YES and NO as the choice buttons.
void DrawQuestion(const Ui &ui, const char *pszKey, int iFocus, const char *pszFirst, const char *pszSecond)
{
    DrawRectangle(0, 0, 640, 480, {0, 0, 0, 0.9f});
    const UiFont *pMain24 = FindFont(ui, "main24");
    const UiFont *pMain28 = FindFont(ui, "main28");
    if (pMain24 == nullptr || pMain28 == nullptr)
        return;
    std::vector<std::string> lines = WrapText(*pMain24, Text(ui, pszKey), 560);
    float flLine = std::round(U(380) - static_cast<float>(lines.size() - 1) * pMain24->m_flLineHeight);
    for (const std::string &text : lines) {
        DrawText(*pMain24, text, 320, flLine, Align::CENTRE, {1, 1, 1, 1}, {0, 0, 0, 0.8f});
        flLine += pMain24->m_flLineHeight;
    }
    const char *ppszKeys[2] = {pszFirst, pszSecond};
    float w = U(469.5f), h = U(81.5f), flGap = U(12);
    float flTop = 240 - (2 * h + flGap) / 2 + U(40);
    for (int i = 0; i < 2; i++) {
        float y = flTop + static_cast<float>(i) * (h + flGap);
        bool bFocused = i == iFocus;
        DrawImage(ui, bFocused ? "Bacchus_GUI_05_AcceptBUTTON_Base_Button_Hovered" : "Bacchus_GUI_05_AcceptBUTTON_Base_Button_Normal", 320 - w / 2, y, w, h);
        Colour text = bFocused ? Colour{1, 1, 1, 1} : Colour{0x4B / 255.0f, 0x50 / 255.0f, 0x5A / 255.0f, 1};
        DrawFittedText(*pMain28, Text(ui, ppszKeys[i]), 320, y + h / 2, w - U(40), text);
    }
}
