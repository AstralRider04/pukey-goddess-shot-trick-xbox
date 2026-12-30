// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

#include "graphics/res.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <iterator>

#ifdef _DEBUG
#include <SDL3/SDL.h>
#include <xodk/runtime/files/safe_save.hpp>
#endif

namespace res {
namespace {

struct Token {
    enum class Type { TEXT, OPEN, CLOSE, CONDITION, END } m_Type = Type::END;
    std::string m_Text;
    int m_iLine = 0;
};

struct Key {
    std::string m_Name, m_Value;
    int m_iLine = 0;
    bool m_bUsed = false;
};

struct Block {
    std::string m_Name;
    int m_iLine = 0;
    std::vector<Key> m_Keys;
    std::vector<Block> m_Blocks;
};

class Reader {
public:
    Reader(std::string_view text, const char *pszFile, bool bWide) : m_Text(text), m_pszFile(pszFile), m_bWide(bWide) {}

    bool Fail(int iLine, const std::string &what)
    {
        if (m_Error.empty())
            m_Error = std::string(m_pszFile) + ":" + std::to_string(iLine) + ": " + what;
        return false;
    }
    const std::string &Error() const { return m_Error; }

    bool ReadFile(Block &root)
    {
        Token name, open, end;
        if (!Next(name) || !Next(open))
            return false;
        if (name.m_Type != Token::Type::TEXT || open.m_Type != Token::Type::OPEN)
            return Fail(name.m_iLine, "a file is one name and its { }");
        root.m_Name = name.m_Text;
        root.m_iLine = name.m_iLine;
        if (!ReadBlock(root) || !Next(end))
            return false;
        return end.m_Type == Token::Type::END || Fail(end.m_iLine, "something after the last }");
    }

private:
    bool Next(Token &token)
    {
        SkipBlanks();
        token = Token{};
        token.m_iLine = m_iLine;
        if (m_nAt >= m_Text.size())
            return true;
        const char c = m_Text[m_nAt++];
        if (c == '{' || c == '}') {
            token.m_Type = c == '{' ? Token::Type::OPEN : Token::Type::CLOSE;
            return true;
        }
        if (c != '"' && c != '[')
            return Fail(m_iLine, std::string("unexpected ") + c + " (names and values go in quotes)");
        const size_t nEnd = m_Text.find_first_of(c == '"' ? "\"\n" : "]\n", m_nAt);
        if (nEnd == std::string_view::npos || m_Text[nEnd] == '\n')
            return Fail(m_iLine, c == '"' ? "a quote is not closed" : "a [ is not closed");
        token.m_Type = c == '"' ? Token::Type::TEXT : Token::Type::CONDITION;
        token.m_Text = m_Text.substr(m_nAt, nEnd - m_nAt);
        m_nAt = nEnd + 1;
        return true;
    }

    void SkipBlanks()
    {
        while (m_nAt < m_Text.size()) {
            const char c = m_Text[m_nAt];
            if (c == '/' && m_Text.substr(m_nAt, 2) == "//") {
                m_nAt = std::min(m_Text.find('\n', m_nAt), m_Text.size());
            } else if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                m_iLine += c == '\n' ? 1 : 0;
                m_nAt++;
            } else {
                return;
            }
        }
    }

    // A [$WIDE] or [!$WIDE], when one is next.
    bool ReadCondition(bool &bHolds)
    {
        bHolds = true;
        const size_t nBefore = m_nAt;
        const int iLineBefore = m_iLine;
        SkipBlanks();
        if (m_nAt >= m_Text.size() || m_Text[m_nAt] != '[') {
            m_nAt = nBefore;
            m_iLine = iLineBefore;
            return true;
        }
        Token token;
        if (!Next(token))
            return false;
        if (token.m_Text != "$WIDE" && token.m_Text != "!$WIDE")
            return Fail(token.m_iLine, "unknown condition [" + token.m_Text + "]");
        bHolds = m_bWide == (token.m_Text[0] == '$');
        return true;
    }

    bool ReadBlock(Block &block)
    {
        for (;;) {
            Token name, value;
            bool bHolds;
            if (!Next(name))
                return false;
            if (name.m_Type == Token::Type::CLOSE)
                return true;
            if (name.m_Type == Token::Type::END)
                return Fail(block.m_iLine, "\"" + block.m_Name + "\" is not closed");
            if (name.m_Type != Token::Type::TEXT)
                return Fail(name.m_iLine, "a name is missing");
            if (!ReadCondition(bHolds) || !Next(value))
                return false;
            if (value.m_Type == Token::Type::OPEN) {
                Block child{name.m_Text, name.m_iLine, {}, {}};
                if (!ReadBlock(child))
                    return false;
                if (!bHolds)
                    continue;
                if (std::any_of(block.m_Blocks.begin(), block.m_Blocks.end(), [&](const Block &b) { return b.m_Name == child.m_Name; }))
                    return Fail(name.m_iLine, "\"" + name.m_Text + "\" is there twice");
                block.m_Blocks.push_back(std::move(child));
                continue;
            }
            if (value.m_Type != Token::Type::TEXT)
                return Fail(name.m_iLine, "\"" + name.m_Text + "\" has no value");
            bool bValueHolds;
            if (!ReadCondition(bValueHolds))
                return false;
            if (!bHolds || !bValueHolds)
                continue;
            if (std::any_of(block.m_Keys.begin(), block.m_Keys.end(), [&](const Key &k) { return k.m_Name == name.m_Text; }))
                return Fail(name.m_iLine, "\"" + name.m_Text + "\" is there twice");
            block.m_Keys.push_back({name.m_Text, value.m_Text, name.m_iLine});
        }
    }

    std::string_view m_Text;
    const char *m_pszFile;
    bool m_bWide;
    size_t m_nAt = 0;
    int m_iLine = 1;
    std::string m_Error;
};

std::vector<std::string> Words(const std::string &text)
{
    std::vector<std::string> words;
    for (size_t nAt = text.find_first_not_of(' '); nAt != std::string::npos;) {
        const size_t nEnd = std::min(text.find(' ', nAt), text.size());
        words.push_back(text.substr(nAt, nEnd - nAt));
        nAt = text.find_first_not_of(' ', nEnd);
    }
    return words;
}

std::optional<float> Number(const std::string &word)
{
    float flValue = 0;
    const char *pszEnd = word.data() + word.size();
    const auto [pszStop, error] = std::from_chars(word.data(), pszEnd, flValue);
    if (error != std::errc() || pszStop != pszEnd || !std::isfinite(flValue))
        return std::nullopt;
    return flValue;
}

// Turns a block's keys into a control's settings; each Take marks its key, and what is left over is a mistake.
class Settings {
public:
    Settings(Block &block, Reader &reader) : m_Block(block), m_Reader(reader) {}

    bool Fail(const Key &key, const std::string &what) { return m_Reader.Fail(key.m_iLine, "\"" + key.m_Name + "\" " + what); }

    const Key *Take(const char *pszName)
    {
        for (Key &key : m_Block.m_Keys)
            if (key.m_Name == pszName) {
                key.m_bUsed = true;
                return &key;
            }
        return nullptr;
    }

    void Text(const char *pszName, std::string &text)
    {
        if (const Key *pKey = Take(pszName))
            text = pKey->m_Value;
    }

    // As many numbers as there are places for them.
    template <size_t N> bool Numbers(const char *pszName, float (&aValues)[N], bool &bFound)
    {
        const Key *pKey = Take(pszName);
        bFound = pKey != nullptr;
        if (!bFound)
            return true;
        const std::vector<std::string> words = Words(pKey->m_Value);
        if (words.size() != N)
            return Fail(*pKey, "takes " + std::to_string(N) + (N == 1 ? " number" : " numbers"));
        for (size_t i = 0; i < N; i++) {
            const std::optional<float> value = res::Number(words[i]);
            if (!value)
                return Fail(*pKey, "has \"" + words[i] + "\", which is not a number");
            aValues[i] = *value;
        }
        return true;
    }

    template <typename T> bool One(const char *pszName, T &value)
    {
        float aValue[1];
        bool bFound;
        if (!Numbers(pszName, aValue, bFound))
            return false;
        if (bFound)
            value = aValue[0];
        return true;
    }

    bool NothingLeft(const std::string &kind)
    {
        for (const Key &key : m_Block.m_Keys)
            if (!key.m_bUsed)
                return Fail(key, "is not a setting of " + kind);
        return true;
    }

private:
    Block &m_Block;
    Reader &m_Reader;
};

struct KindName {
    const char *m_pszName;
    Kind m_Kind;
};
constexpr KindName KINDS[] = {{"Image", Kind::IMAGE}, {"Label", Kind::LABEL}, {"Button", Kind::BUTTON}, {"Custom", Kind::CUSTOM}, {"List", Kind::LIST}};

struct AlignName {
    const char *m_pszName;
    Align m_Align;
};
constexpr AlignName ALIGNS[] = {{"west", Align::LEFT}, {"center", Align::CENTRE}, {"east", Align::RIGHT}};

template <typename T, size_t N> const T *FindNamed(const T (&aNames)[N], const std::string &name)
{
    const T *pFound = std::find_if(std::begin(aNames), std::end(aNames), [&](const T &t) { return name == t.m_pszName; });
    return pFound == std::end(aNames) ? nullptr : pFound;
}

bool BuildChildren(Block &block, Reader &reader, Control &parent);

std::optional<size_t> FindBeside(const Block &parent, const std::string &name)
{
    for (size_t i = 0; i < parent.m_Blocks.size(); i++)
        if (parent.m_Blocks[i].m_Name == name)
            return i;
    return std::nullopt;
}

bool BuildPlace(const Block &parent, Settings &settings, Control &control)
{
    float aSize[2], aPadding[4];
    bool bSize, bPadding;
    if (!settings.One("xpos", control.m_X) || !settings.One("ypos", control.m_Y) || !settings.Numbers("size", aSize, bSize))
        return false;
    if (bSize) {
        control.m_flWide = aSize[0];
        control.m_Tall = aSize[1];
    }
    if (!settings.One("wide", control.m_flWide) || !settings.One("tall", control.m_Tall))
        return false;
    if (const Key *pKey = settings.Take("below")) {
        control.m_Below = FindBeside(parent, pKey->m_Value);
        if (!control.m_Below)
            return settings.Fail(*pKey, "names \"" + pKey->m_Value + "\", which is not beside it");
    }
    if (const Key *pKey = settings.Take("gap")) {
        const std::vector<std::string> words = Words(pKey->m_Value);
        const std::optional<float> size = words.empty() ? std::nullopt : Number(words[0]);
        if (!size || words.size() > 2 || (words.size() == 2 && words[1] != "lines"))
            return settings.Fail(*pKey, "takes a number, or a number and \"lines\"");
        control.m_Gap = {*size, words.size() == 2};
    }
    if (const Key *pKey = settings.Take("wrap")) {
        for (const std::string &name : Words(pKey->m_Value)) {
            const std::optional<size_t> which = FindBeside(parent, name);
            if (!which)
                return settings.Fail(*pKey, "names \"" + name + "\", which is not beside it");
            control.m_Wrapped.push_back(*which);
        }
        if (!settings.One("mintall", control.m_flLeastTall) || !settings.Numbers("padding", aPadding, bPadding))
            return false;
        if (bPadding)
            control.m_Padding = {aPadding[0], aPadding[1], aPadding[2], aPadding[3]};
    }
    return true;
}

bool BuildText(Settings &settings, Control &control)
{
    settings.Text("font", control.m_Font);
    if (!settings.One("scale", control.m_flScale) || !settings.One("linespacing", control.m_flLineSpacing))
        return false;
    if (control.m_Kind != Kind::LABEL)
        return true;
    float aColour[3], flWordWrap = 0;
    bool bColour;
    if (!settings.One("baseline", control.m_Baseline) || !settings.One("wordwrap", flWordWrap) || !settings.Numbers("textcolor", aColour, bColour))
        return false;
    control.m_bWordWrap = flWordWrap != 0;
    if (bColour)
        control.m_TextColour = {aColour[0] / 255, aColour[1] / 255, aColour[2] / 255, 1};
    if (const Key *pKey = settings.Take("textAlignment")) {
        const AlignName *pAlign = FindNamed(ALIGNS, pKey->m_Value);
        if (pAlign == nullptr)
            return settings.Fail(*pKey, "is west, center or east");
        control.m_Align = pAlign->m_Align;
    }
    return true;
}

bool BuildControl(const Block &parent, Block &block, Reader &reader, Control &control)
{
    Settings settings(block, reader);
    control.m_Name = block.m_Name;
    const Key *pKind = settings.Take("ControlName");
    if (pKind == nullptr)
        return reader.Fail(block.m_iLine, "\"" + block.m_Name + "\" has no ControlName");
    const KindName *pFound = FindNamed(KINDS, pKind->m_Value);
    if (pFound == nullptr)
        return settings.Fail(*pKind, "is Image, Label, Button, Custom or List, not \"" + pKind->m_Value + "\"");
    control.m_Kind = pFound->m_Kind;
    if (!BuildPlace(parent, settings, control))
        return false;
    if (control.m_Kind == Kind::IMAGE || control.m_Kind == Kind::LABEL)
        settings.Text("image", control.m_Image);
    if (control.m_Kind == Kind::LABEL || control.m_Kind == Kind::BUTTON)
        settings.Text("labelText", control.m_Text);
    if ((control.m_Kind == Kind::LABEL || control.m_Kind == Kind::CUSTOM) && !BuildText(settings, control))
        return false;
    if (control.m_Kind == Kind::LABEL && control.m_Font.empty())
        return reader.Fail(block.m_iLine, "\"" + block.m_Name + "\" has no font");
    if (control.m_Kind == Kind::LIST && !settings.One("step", control.m_flStep))
        return false;
    if (!settings.NothingLeft(pKind->m_Value))
        return false;
    if (control.m_Kind != Kind::LIST && !block.m_Blocks.empty())
        return reader.Fail(block.m_Blocks[0].m_iLine, "only a List holds other controls");
    return BuildChildren(block, reader, control);
}

// The order to place them in: each after the ones it is below or wraps.
bool OrderChildren(const Block &block, Reader &reader, Control &parent)
{
    const std::vector<Control> &children = parent.m_Children;
    std::vector<bool> placed(children.size(), false);
    while (parent.m_Order.size() < children.size()) {
        const size_t nBefore = parent.m_Order.size();
        for (size_t i = 0; i < children.size(); i++) {
            const Control &c = children[i];
            const bool bReady = (!c.m_Below || placed[*c.m_Below]) && std::all_of(c.m_Wrapped.begin(), c.m_Wrapped.end(), [&](size_t n) { return placed[n]; });
            if (placed[i] || !bReady)
                continue;
            placed[i] = true;
            parent.m_Order.push_back(i);
        }
        if (parent.m_Order.size() == nBefore) {
            const auto stuck = static_cast<size_t>(std::find(placed.begin(), placed.end(), false) - placed.begin());
            return reader.Fail(block.m_Blocks[stuck].m_iLine, "\"" + children[stuck].m_Name + "\" is placed by something that is placed by it");
        }
    }
    return true;
}

bool BuildChildren(Block &block, Reader &reader, Control &parent)
{
    for (Block &child : block.m_Blocks)
        if (!BuildControl(block, child, reader, parent.m_Children.emplace_back()))
            return false;
    return OrderChildren(block, reader, parent);
}

bool BuildPanel(Block &block, Reader &reader, Panel &panel)
{
    Settings settings(block, reader);
    float aCentre[2];
    bool bCentre;
    if (!settings.One("xpos", panel.m_Root.m_X) || !settings.One("ypos", panel.m_Root.m_Y) || !settings.One("scale", panel.m_Root.m_flScale) || !settings.Numbers("center", aCentre, bCentre))
        return false;
    if (bCentre) {
        panel.m_CentreX = aCentre[0];
        panel.m_CentreY = aCentre[1];
    }
    return settings.NothingLeft("the whole file") && BuildChildren(block, reader, panel.m_Root);
}

struct Scaled {
    Scaled(float x, float y, float flScale)
    {
        glPushMatrix();
        glTranslatef(x, y, 0);
        glScalef(flScale, flScale, 1);
    }
    ~Scaled() { glPopMatrix(); }
    Scaled(const Scaled &) = delete;
    Scaled &operator=(const Scaled &) = delete;
};

// A control in its place this frame.
struct Placed {
    Rect m_Rect;
    bool m_bShown = true;
    const UiFont *m_pFont = nullptr;
    std::vector<std::string> m_Lines;
    float m_flLineHeight = 0;  // pixels
};

struct Union {
    std::optional<Rect> m_Rect;

    void Add(const Rect &r)
    {
        if (!m_Rect) {
            m_Rect = r;
            return;
        }
        const float x = std::min(m_Rect->x, r.x), y = std::min(m_Rect->y, r.y);
        m_Rect = Rect{x, y, std::max(m_Rect->Right(), r.Right()) - x, std::max(m_Rect->Bottom(), r.Bottom()) - y};
    }
};

class Drawing {
public:
    Drawing(const Ui &ui, const Values &values, float flOpacity) : m_Ui(ui), m_Values(values), m_flOpacity(flOpacity) {}

    std::vector<Placed> Place(const Control &parent, const Texts &texts) const
    {
        std::vector<Placed> placed(parent.m_Children.size());
        for (size_t i : parent.m_Order) {
            const Control &control = parent.m_Children[i];
            placed[i] = Measure(control, texts);
            PutInPlace(control, placed, placed[i]);
        }
        return placed;
    }

    void DrawAll(const Control &parent, const std::vector<Placed> &placed, const Texts &texts) const
    {
        for (size_t i = 0; i < placed.size(); i++)
            if (placed[i].m_bShown)
                DrawOne(parent.m_Children[i], placed[i], texts);
    }

private:
    // The %names% in it filled in.
    static std::string Fill(const std::string &pattern, const Texts &texts)
    {
        std::string filled;
        size_t nAt = 0;
        for (;;) {
            const size_t nOpen = pattern.find('%', nAt), nClose = nOpen == std::string::npos ? nOpen : pattern.find('%', nOpen + 1);
            if (nClose == std::string::npos)
                return filled + pattern.substr(nAt);
            filled += pattern.substr(nAt, nOpen - nAt);
            if (const auto found = texts.find(pattern.substr(nOpen + 1, nClose - nOpen - 1)); found != texts.end())
                filled += found->second;
            nAt = nClose + 1;
        }
    }

    // #KEY: the game's own text of that name.
    std::string TextOf(const Control &control, const Texts &texts) const
    {
        const std::string text = Fill(control.m_Text, texts);
        return control.m_Text.starts_with('#') ? Text(m_Ui, text.c_str() + 1) : text;
    }

    Placed Measure(const Control &control, const Texts &texts) const
    {
        Placed placed;
        placed.m_Rect.w = control.m_flWide;
        placed.m_Rect.h = control.m_Tall.value_or(0);
        if (!control.m_Font.empty()) {
            placed.m_pFont = FindFont(m_Ui, control.m_Font.c_str());
            placed.m_bShown = placed.m_pFont != nullptr;
            if (placed.m_bShown)
                placed.m_flLineHeight = 2 * HalfHeight(*placed.m_pFont) * control.m_flLineSpacing * control.m_flScale;
        }
        if (control.m_Kind == Kind::CUSTOM) {
            placed.m_bShown = placed.m_bShown && m_Values.m_Drawers.contains(control.m_Name);
            if (!control.m_Tall)
                placed.m_Rect.h = placed.m_flLineHeight / U(1);
        }
        if (control.m_Kind == Kind::LABEL && placed.m_bShown) {
            const std::string text = TextOf(control, texts);
            placed.m_bShown = !text.empty();
            placed.m_Lines = control.m_bWordWrap ? WrapText(*placed.m_pFont, text, U(control.m_flWide) / control.m_flScale) : std::vector{text};
            if (!control.m_Tall)
                placed.m_Rect.h = placed.m_flLineHeight * static_cast<float>(placed.m_Lines.size()) / U(1);
        }
        return placed;
    }

    static void PutInPlace(const Control &control, const std::vector<Placed> &placed, Placed &own)
    {
        Rect &rect = own.m_Rect;
        if (!control.m_Wrapped.empty()) {
            Union content;
            for (size_t n : control.m_Wrapped)
                if (placed[n].m_bShown)
                    content.Add(placed[n].m_Rect);
            const Rect inside = content.m_Rect.value_or(Rect{});
            const float flTall = std::max(inside.h, control.m_flLeastTall);
            const Rect &pad = control.m_Padding;
            rect = {inside.x - pad.x, inside.y - (flTall - inside.h) / 2 - pad.y, pad.x + inside.w + pad.w, pad.y + flTall + pad.h};
        }
        if (control.m_Below) {
            const Rect &above = placed[*control.m_Below].m_Rect;
            const float flGap = control.m_Gap.m_flSize * (control.m_Gap.m_bInLines ? own.m_flLineHeight / U(1) : 1);
            rect.x = above.x + (above.w - rect.w) / 2;
            rect.y = above.Bottom() + (own.m_bShown ? flGap : 0);
        }
        rect.x = control.m_X.value_or(rect.x);
        rect.y = control.m_Y.value_or(rect.y);
        if (!own.m_bShown)
            rect.h = 0;
    }

    Colour White() const { return {1, 1, 1, m_flOpacity}; }

    void DrawPictureOf(const Control &control, const Rect &r) const
    {
        if (control.m_Image.empty())
            return;
        if (!control.m_Image.starts_with('$')) {
            DrawImage(m_Ui, control.m_Image.c_str(), U(r.x), U(r.y), U(r.w), U(r.h), White());
            return;
        }
        const auto found = m_Values.m_Pictures.find(control.m_Image.substr(1));
        if (found != m_Values.m_Pictures.end() && found->second != 0)
            DrawTexture(found->second, U(r.x), U(r.y), U(r.w), U(r.h), 1, 1, White());
    }

    void DrawLabel(const Control &control, const Placed &placed) const
    {
        const Rect &r = placed.m_Rect;
        const UiFont &font = *placed.m_pFont;
        const float x = U(control.m_Align == Align::LEFT ? r.x : control.m_Align == Align::RIGHT ? r.Right() : r.x + r.w / 2);
        const Colour colour = {control.m_TextColour.m_flR, control.m_TextColour.m_flG, control.m_TextColour.m_flB, m_flOpacity};
        if (control.m_bWordWrap) {
            float flBaseline = U(r.y) + font.m_flAscent * control.m_flScale;
            for (const std::string &line : placed.m_Lines) {
                DrawLine(control, font, line, x, std::round(flBaseline), colour);
                flBaseline += placed.m_flLineHeight;
            }
            return;
        }
        const float flBaseline = control.m_Baseline ? U(*control.m_Baseline) : std::round(U(r.y + r.h / 2) + HalfHeight(font) * control.m_flScale);
        DrawLine(control, font, placed.m_Lines[0], x, flBaseline, colour);
    }

    static void DrawLine(const Control &control, const UiFont &font, const std::string &line, float x, float flBaseline, Colour colour)
    {
        if (control.m_flScale == 1) {
            DrawText(font, line, x, flBaseline, control.m_Align, colour);
            return;
        }
        const Scaled scaled(x, flBaseline, control.m_flScale);
        DrawText(font, line, 0, 0, control.m_Align, colour);
    }

    void DrawCustom(const Control &control, const Placed &placed) const
    {
        const Drawer &drawer = m_Values.m_Drawers.at(control.m_Name);
        if (control.m_flScale == 1 || placed.m_pFont != nullptr) {
            drawer(placed.m_Rect, placed.m_pFont);
            return;
        }
        const Scaled scaled(U(placed.m_Rect.x), U(placed.m_Rect.y), control.m_flScale);
        drawer({0, 0, placed.m_Rect.w / control.m_flScale, placed.m_Rect.h / control.m_flScale}, nullptr);
    }

    void DrawList(const Control &control, const Rect &r) const
    {
        const auto found = m_Values.m_Lists.find(control.m_Name);
        if (found == m_Values.m_Lists.end())
            return;
        float y = r.y;
        for (const Texts &item : found->second) {
            std::vector<Placed> placed = Place(control, item);
            for (Placed &p : placed) {
                p.m_Rect.x += r.x;
                p.m_Rect.y += y;
            }
            DrawAll(control, placed, item);
            y += control.m_flStep;
        }
    }

    void DrawOne(const Control &control, const Placed &placed, const Texts &texts) const
    {
        const Rect &r = placed.m_Rect;
        switch (control.m_Kind) {
        case Kind::IMAGE: DrawPictureOf(control, r); break;
        case Kind::LABEL:
            DrawPictureOf(control, r);
            DrawLabel(control, placed);
            break;
        case Kind::BUTTON: DrawPlainButton(m_Ui, Fill(control.m_Text, texts).c_str() + (control.m_Text.starts_with('#') ? 1 : 0), r.x, r.y, r.w, r.h, true, m_flOpacity); break;
        case Kind::CUSTOM: DrawCustom(control, placed); break;
        case Kind::LIST: DrawList(control, r); break;
        }
    }

    const Ui &m_Ui;
    const Values &m_Values;
    float m_flOpacity;
};

#ifdef _DEBUG
File *g_pFiles = nullptr;
#endif

} // namespace

bool Parse(std::string_view text, const char *pszFile, bool bWide, Panel &panel, std::string &error)
{
    Reader reader(text, pszFile, bWide);
    Block root;
    Panel read;
    if (!reader.ReadFile(root) || !BuildPanel(root, reader, read)) {
        error = reader.Error();
        return false;
    }
    panel = std::move(read);
    return true;
}

void Draw(const Ui &ui, const Panel &panel, const Values &values, float flOpacity)
{
    const Drawing drawing(ui, values, flOpacity);
    std::vector<Placed> placed = drawing.Place(panel.m_Root, values.m_Texts);
    if (panel.m_CentreX) {
        Union all;
        for (const Placed &p : placed)
            if (p.m_bShown)
                all.Add(p.m_Rect);
        const Rect bounds = all.m_Rect.value_or(Rect{});
        const float flAcross = *panel.m_CentreX - (bounds.x + bounds.w / 2), flDown = values.m_CentreY.value_or(*panel.m_CentreY) - (bounds.y + bounds.h / 2);
        for (Placed &p : placed) {
            p.m_Rect.x += flAcross;
            p.m_Rect.y += flDown;
        }
    }
    const Control &root = panel.m_Root;
    if (!root.m_X && !root.m_Y && root.m_flScale == 1) {
        drawing.DrawAll(root, placed, values.m_Texts);
        return;
    }
    const Scaled scaled(U(root.m_X.value_or(0)), U(root.m_Y.value_or(0)), root.m_flScale);
    drawing.DrawAll(root, placed, values.m_Texts);
}

File::File(const char *pszName, const char *pszBuiltIn) : m_pszName(pszName), m_pszBuiltIn(pszBuiltIn)
{
#ifdef _DEBUG
    m_pNext = g_pFiles;
    g_pFiles = this;
#endif
}

bool File::Read(std::string_view text, std::string &error)
{
    Panel panel;
    if (!Parse(text, m_pszName, IsWidescreen(), panel, error))
        return false;
    m_Panel = std::move(panel);
    return true;
}

void File::Draw(const Ui &ui, const Values &values, float flOpacity)
{
    if (!m_Panel && !m_bTried) {
        m_bTried = true;
        if (std::string error; !Read(m_pszBuiltIn, error))
            std::printf("res: %s\n", error.c_str());
    }
    if (m_Panel)
        res::Draw(ui, *m_Panel, values, flOpacity);
}

#ifdef _DEBUG
std::string ReloadAll()
{
    namespace safe_save = xodk::runtime::files::safe_save;
    const char *pszBase = SDL_GetBasePath();
    const std::string folder = std::string(pszBase != nullptr ? pszBase : "") + "resource\\ui\\";
    int iRead = 0;
    std::string firstError;
    for (File *pFile = g_pFiles; pFile != nullptr; pFile = pFile->m_pNext) {
        std::string text, error;
        if (safe_save::ReadFileContents((folder + pFile->m_pszName).c_str(), &text) != safe_save::Result::SUCCESS)
            error = std::string(pFile->m_pszName) + " is not there";
        else if (pFile->Read(text, error))
            iRead++;
        if (firstError.empty())
            firstError = error;
        if (!error.empty())
            std::printf("res: %s\n", error.c_str());
    }
    return firstError.empty() ? std::to_string(iRead) + " .res files read" : firstError;
}
#endif

} // namespace res
