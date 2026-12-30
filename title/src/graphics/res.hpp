// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// Screens laid out by text files in the manner of Source's .res (title/resource/ui, docs/res.md): the file says where things go,
// the code what they are. The files are built into the program; a debug build reads them again from its folder (ReloadAll).
#pragma once

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "graphics/ui.hpp"

namespace res {

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;

    float Right() const { return x + w; }
    float Bottom() const { return y + h; }
};

enum class Kind { IMAGE, LABEL, BUTTON, CUSTOM, LIST };

struct Gap {
    float m_flSize = 0;
    bool m_bInLines = false;  // of the control's own text, not units
};

struct Control {
    std::string m_Name;
    Kind m_Kind = Kind::IMAGE;
    std::string m_Image, m_Font, m_Text;
    std::optional<float> m_X, m_Y, m_Baseline;
    std::optional<float> m_Tall;
    float m_flWide = 0, m_flScale = 1;
    std::optional<size_t> m_Below;  // which of the controls beside it
    std::vector<size_t> m_Wrapped;
    Gap m_Gap;
    Rect m_Padding;  // left, top, right, bottom
    float m_flLeastTall = 0, m_flLineSpacing = 1, m_flStep = 0;
    bool m_bWordWrap = false;
    Align m_Align = Align::CENTRE;
    Colour m_TextColour = {1, 1, 1, 1};
    std::vector<Control> m_Children;
    std::vector<size_t> m_Order;  // the children, each after those it is placed by
};

// The file's own block: a control that only holds others.
struct Panel {
    Control m_Root;
    std::optional<float> m_CentreX, m_CentreY;
};

using Texts = std::map<std::string, std::string>;
// Draws a Custom control in its place. pFont: the control's font, null without one.
using Drawer = std::function<void(const Rect &rect, const UiFont *pFont)>;

// What the code fills in, by the names the file uses.
struct Values {
    Texts m_Texts;                              // %name%
    std::map<std::string, GLuint> m_Pictures;   // $name
    std::map<std::string, Drawer> m_Drawers;    // the Custom controls; one without a drawer takes no room
    std::map<std::string, std::vector<Texts>> m_Lists;
    std::optional<float> m_CentreY;             // in place of the file's
};

// False with "<file>:<line>: what is wrong" in error, and panel as it was.
bool Parse(std::string_view text, const char *pszFile, bool bWide, Panel &panel, std::string &error);
void Draw(const Ui &ui, const Panel &panel, const Values &values, float flOpacity);

class File {
public:
    File(const char *pszName, const char *pszBuiltIn);
    File(const File &) = delete;
    File &operator=(const File &) = delete;

    void Draw(const Ui &ui, const Values &values, float flOpacity);

private:
    bool Read(std::string_view text, std::string &error);

    const char *m_pszName, *m_pszBuiltIn;
    std::optional<Panel> m_Panel;
    bool m_bTried = false;

#ifdef _DEBUG
    File *m_pNext;
    friend std::string ReloadAll();
#endif
};

#ifdef _DEBUG
// Every file again from the program's folder: how many, or the first mistake (that file then keeps the layout it had).
std::string ReloadAll();
#endif

} // namespace res
