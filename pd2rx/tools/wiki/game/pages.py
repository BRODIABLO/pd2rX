"""The content file as layout panels in the Dark Cathedral look: menu, page and contents columns."""

import re
from itertools import groupby
from typing import NamedTuple

from .. import marks, menu as site_menu
from ..properties import counted
from ..site import renderer_of
from ..site.runewords import kinds, order
from .groups import CLASS_PAGES, MENU

NS = "pd2rx-wiki"
GOLD, WHITE, GREY, BLUE, ORANGE, GREEN, LIGHT, RED = (
    "$FontColor" + name for name in ("Gold", "White", "Grey", "Blue", "Orange", "Green", "LightGold", "Red"))
CRIMSON = [0.62, 0.06, 0.09, 0.75]
CARD = [0.0, 0.0, 0.0, 0.42]
STRIPE = [1.0, 1.0, 1.0, 0.045]
HEAD = [0.35, 0.03, 0.05, 0.35]
MENU_WIDTH, PAGE_WIDTH, CONTENTS_WIDTH, HEIGHT = 440, 1950, 500, 1635
FRAMES = {"menu": (MENU_WIDTH, HEIGHT), "contents": (CONTENTS_WIDTH, HEIGHT)}
VIEW_TOP, VIEW, BAR_TOP, BAR = 190, 1400, 254, 1272
TAB, TAB_WIDTH, TAB_HEIGHT, TAB_PITCH = "panel/pd2rx/collection/unified/lower_tabs", 345, 68, 78
HEAD_HEIGHT, HEAD_PITCH, TREE_PITCH, GROUP_GAP = 54, 70, 46, 14
SIDE_TOP = 150  # of the menu's and Contents' own scroll views
TEXT_WIDTH = 1790  # of the scrolled page
PITCH = 1.5  # line height / point size, measured in game
LEVELS = (1, 5, 10, 15, 20, 25, 30, 40, 50, 60)
HARD_LEVELS = (0, 1, 5, 10, 15, 20)
LABEL_WIDTH, VALUE_WIDTH = 500, 125
MIN_GAP = 18  # between two numbers of neighbouring columns: 6 pixels at 720p
CREDITS = ("Based on Skorbis", "Ingame Wiki", "(MIT), with work", "by Finkster", "and jeffjks")
TEXT_CREDIT = ("Text: PD2 Wiki,", "CC BY-SA 4.0")
FOOTER_SIZE, FOOTER_PITCH = 28, 42
CONTENTS_PITCH = 56


class Page(NamedTuple):
    target: str  # the page's id in the content file, which the menu's entries name
    all_page: str | None  # the "All ..." page it belongs to: a class names it, not its trees
    panel: str
    label: str
    title: str
    column: "Column"


def slug(name):
    """A panel name: it is a file name, and ":" and "/" end a part of a UI message."""
    return re.sub(r"[^\w-]", "", name)


def plain(text):
    """Game text: plain hyphens, and no "~", which reads as a minus sign in the game font."""
    return re.sub(r"~\s*", "about ", str(text).replace("\u2014", "-").replace("\u2013", "-"))


def widget(kind, name, fields, children=None):
    node = {"type": kind, "name": name, "fields": fields}
    if children is not None:
        node["children"] = children
    return node


def rect(x, y, width=None, height=None):
    out = {"x": round(x), "y": round(y)}
    if width is not None:
        out.update(width=round(width), height=round(height))
    return out


def image(name, x, y, filename, **fields):
    return widget("ImageWidget", name, {"rect": rect(x, y), "filename": filename, **fields})


def box(name, x, y, width, height, color):
    return widget("RectangleWidget", name, {"rect": rect(x, y, width, height), "color": color})


class Column:
    """Widgets in a column, with the font that says how much room their text needs."""

    def __init__(self, font):
        self.font, self.children, self.marks, self.y = font, [], [], 20

    def name(self, letter):
        return f"{letter}{len(self.children)}"

    def text(self, x, y, width, height, text, color, size, align="left", top=False):
        style = {"fontColor": color, "pointSize": size, "alignment": {"h": align, "v": "top" if top else "center"},
                 "options": {"lineWrap": False, "newlineHandling": "standard"}}
        if top:
            style["spacing"] = {"leading": 1.0}
        self.children.append(widget("TextBoxWidget", self.name("T"),
                                    {"rect": rect(x, y, width, height), "text": text, "style": style}))

    def line(self, x, y, width, text, color=WHITE, size=30, align="left"):
        """One line, made smaller when it is too wide; returns its height."""
        text = plain(text)
        self.text(x, y, width, size * PITCH, text, color, self.font.fit(text, width, size), align)
        return size * PITCH

    def block(self, x, y, width, paragraphs, color=WHITE, size=30):
        """Wrapped paragraphs in one widget; returns its height."""
        lines = [line for text in paragraphs for line in self.font.wrap(plain(text), width, size)]
        height = size * PITCH * len(lines)
        self.text(x, y, width, height, "\n".join(lines), color, size, top=True)
        return height

    def box(self, x, y, width, height, color):
        self.children.append(box(self.name("R"), x, y, width, height, color))


def runeword_page(font, page):
    column = Column(font)
    explanations(column, page.get("imported_intro", []))
    ends, card, group = [column.y + 20] * 2, 890, None
    inner = card - 44
    for entry in sorted(order(page["entries"]), key=lambda e: e["required_level"]):
        level = entry["required_level"] // 10 * 10
        if level != group:
            group, label = level, f"Level {level}-{level + 9}"
            top = max(ends) + 8
            column.marks.append((label, top))
            column.line(10, top, 800, label, GOLD, 38)
            ends = [top + 70] * 2
        side = 0 if ends[0] <= ends[1] else 1
        x, top = 10 + side * (card + 16), ends[side]
        at = len(column.children)
        column.box(x, top, card, 1, CARD)
        column.box(x, top, card, 3, CRIMSON)
        y = top + 14
        y += column.line(x + 22, y, inner, entry["name"], GOLD, 38)
        if entry.get("checking"):
            y += column.line(x + 22, y, inner, marks.LABEL, RED, 26)
        y += column.block(x + 22, y, inner, [" + ".join(entry["runes"])], ORANGE)
        y += column.block(x + 22, y, inner, [f"Required Level: {entry['required_level']}"], LIGHT)
        for variant in entry["variants"]:
            excluded = f" (not {kinds(variant['excluded'])})" if variant["excluded"] else ""
            types = f"{entry['sockets']}-Socket {kinds(variant['types'])}{excluded}"
            y += column.block(x + 22, y, inner, [types], LIGHT)
            y += column.block(x + 22, y + 6, inner, [line["text"] for line in variant["lines"]], BLUE) + 6
        for note in notes_of(entry):
            y += column.block(x + 22, y + 6, inner, [note["text"]], look(note), 26) + 6
        height = y - top + 18
        column.children[at]["fields"]["rect"]["height"] = round(height)
        ends[side] += height + 18
    column.y = max(ends)
    return column


def look(item):
    """The color of an imported statement: green when we corrected it, grey until it is checked."""
    return GREEN if item.get("corrected") else WHITE if item.get("checked") else GREY


def explanations(column, sections):
    """The wiki's sections before the entries: one text block per run of statements with the same look and depth.

    A statement nobody has checked is left out, and so is a section with nothing else."""
    for section in sections:
        shown = [block for block in section["blocks"] if block["checked"] or block["corrected"]]
        if not shown:
            continue
        column.marks.append((section["heading"], column.y))
        column.y += column.line(10, column.y, TEXT_WIDTH, section["heading"], GOLD, 38) + 8
        for (color, depth), run in groupby(shown, key=lambda block: (look(block), block["depth"])):
            x = 10 + 40 * depth
            texts = [f"- {block['text']}" if depth else block["text"] for block in run]
            column.y += column.block(x, column.y, TEXT_WIDTH + 10 - x, texts, color, 28) + 6
        column.y += 18


def notes_of(entry):
    """The wiki's notes with our corrections in them. `corrections` is never printed: it can hold wiki markup."""
    return entry.get("imported", {}).get("notes", [])


def skill_tables(column, entry):
    """One table per run of levels, ours and the wiki's rows of the same levels together."""
    imported = entry.get("imported", {}).get("rows", [])
    replaced = {row["label"] for row in imported if row.get("replaced_by_pd2rx")}
    groups = {}
    for row in entry["rows"]:
        color = GREEN if row["label"] in replaced else WHITE
        groups.setdefault(counted(row), []).append((row, color))
    for row in imported:
        if not row.get("replaced_by_pd2rx"):
            groups.setdefault(counted(row), []).append((row, look(row)))
    for (name, *columns), rows in groups.items():
        shown = {"Level": LEVELS, "Hard Level": HARD_LEVELS}.get(name)
        places = [i for i, column in enumerate(columns) if shown is None or int(column) in shown]
        # a counter's table (Charges, Consecutive Casts) is one line a row: its columns pass the page's widget limit
        header = name if shown else f"{name}: {' / '.join(columns)}"
        column.y += 6
        column.box(10, column.y, TEXT_WIDTH, 50, HEAD)
        column.line(24, column.y + 3, LABEL_WIDTH, header, GOLD, 28)
        for i, place in enumerate(places if shown else []):
            column.line(530 + i * VALUE_WIDTH, column.y + 3, VALUE_WIDTH, columns[place], GOLD, 28, "center")
        column.y += 52
        for number, (row, color) in enumerate(rows):
            if number % 2 == 0:
                column.box(10, column.y, TEXT_WIDTH, 48, STRIPE)
            values = [str(row["values"][place]) for place in places]
            if shown:
                column.line(24, column.y + 2, LABEL_WIDTH, row["label"], color, 28)
                for i, value in enumerate(values):
                    column.line(530 + i * VALUE_WIDTH + MIN_GAP / 2, column.y + 2, VALUE_WIDTH - MIN_GAP, value, color,
                                28, "center")
            else:
                column.line(24, column.y + 2, TEXT_WIDTH - 24, f"{row['label']}: {' / '.join(values)}", color, 28)
            column.y += 48
        column.y += 14


def skill_page(font, page, icons, color_key=True):
    """`color_key=False`: a page with no colored statement to explain."""
    column = Column(font)
    shown = [item for entry in page["entries"] for kind in ("rows", "synergies", "notes")
             for item in entry.get("imported", {}).get(kind, []) if not item.get("replaced_by_pd2rx")]
    key = ["Green: corrected for pd2rX."] + \
        (["Grey: from the PD2 wiki, not checked."] if GREY in map(look, shown) else [])
    if color_key:
        column.y += column.block(10, column.y, TEXT_WIDTH, key, GREY, 26) + 10
    explanations(column, page.get("imported_intro", []))
    for entry in sorted(page["entries"], key=lambda e: e.get("imported", {}).get("order", len(page["entries"]))):
        extra = entry.get("imported", {})
        column.y += 24
        column.marks.append((entry["name"], column.y))
        column.box(10, column.y, TEXT_WIDTH, 3, CRIMSON)
        column.y += 18
        column.children.append(widget("ImageWidget", column.name("I"), {
            "rect": {"x": 10, "y": round(column.y), "scale": 0.9}, "filename": icon_file(entry) if "icons" in entry else icons,
            "frame": entry.get("icon_frame", 0)}))
        column.line(150, column.y - 4, 900, entry["name"], GOLD, 42)
        if entry.get("checking"):  # on the name's row, at the right edge: it costs no height
            column.line(1070, column.y + 4, TEXT_WIDTH - 1060, marks.LABEL, RED, 30, "right")
        fixed = entry.get("fixed", [])  # ours; the wiki's line of the same label gives way
        ours = {f["label"] for f in fixed}
        facts = [f for f in extra.get("facts", []) if f["label"] not in ours]
        about = [entry["description"][:1].upper() + entry["description"][1:],
                 f"Required Level: {entry['required_level']}",
                 *(f"{f['label']}: {f['value']}" for f in facts if f["label"] == "Required Skills")]
        height = column.block(150, column.y + 60, TEXT_WIDTH - 150, about, LIGHT)
        column.y += max(130, 60 + height) + 8
        rest = [f"{f['label']}: {f['value']}" for f in [*fixed, *facts] if f["label"] != "Required Skills"]
        if rest:
            column.y += column.block(10, column.y, TEXT_WIDTH, rest, ORANGE) + 8
        skill_tables(column, entry)
        # a synergy without a skill is a whole line of the game's tooltip
        ours = [f"{s['skill']}: {s['effect']}" if s["skill"] else s["effect"] for s in entry["synergies"]]
        theirs = extra.get("synergies", [])
        if ours or theirs:
            column.y += column.block(10, column.y, TEXT_WIDTH, [f"{entry['name']} Receives Bonuses From:"], LIGHT)
            for lines, color in [(ours, BLUE)] + [([s["text"] for s in theirs if look(s) == color], color)
                                                  for color in (WHITE, GREY, GREEN)]:
                if lines:
                    column.y += column.block(40, column.y, TEXT_WIDTH - 30, lines, color)
            column.y += 8
        for color in (WHITE, GREY, GREEN):
            lines = [f"- {n['text']}" for n in notes_of(entry) if look(n) == color]
            if lines:
                column.y += column.block(10, column.y, TEXT_WIDTH, lines, color) + 8
    return column


def pages(content, font):
    """Every page of the content file, in its order."""
    links = {}  # {page id: panel}, for a renderer's links; an "All ..." page is its first page
    for topic in content["topics"]:
        for page in topic["pages"]:
            links[page["id"]] = slug(page["id"])
            if "all_page" in topic:
                links.setdefault(topic["all_page"]["id"], slug(page["id"]))
    out = []
    for topic in content["topics"]:
        topic = {**topic, "links": links}
        lay_out = renderer_of(topic["kind"], f"{__package__}.renderers", "page").page
        for page in topic["pages"]:
            _group, _label, title, column = lay_out(font, topic, page)
            out.append(Page(page["id"], topic.get("all_page", {}).get("id"), slug(page["id"]), page["label"], title,
                            column))
    return out


def icon_file(owner):
    """The layout name of the sprite a topic or an entry names in `icons`, a checkout path."""
    path = owner["icons"]["sprite"]
    return path.split("hd/global/ui/")[1].removesuffix(".sprite").replace("/", "\\")


def place(page):
    """The menu target of a page: itself, or for a tree of a class the class."""
    return page.all_page if page.all_page in CLASS_PAGES else page.target


def groups(every):
    """[(title, [(target, label, pages)])] of the written pages in the menu's order: one page, or a class's trees."""
    listed = {target for _title, entries in MENU for target, _label in entries}
    places = [place(page) for page in every]
    lost = [place for place in places if place not in listed]
    if lost:
        raise SystemExit(f"in-game wiki: no place in the menu (game/groups.py) for {', '.join(lost)}")
    out = []
    for title, entries in MENU:
        found = []
        for target, label in entries:
            wanted = target if target in places else site_menu.ALIASES.get(target, target)
            found.append((target, label, [page for page, at in zip(every, places) if at == wanted]))
        found = [entry for entry in found if entry[2]]
        if found:
            out.append((title, found))
    return out


def button(name, x, y, text, color, size, page, width=None, height=None, **more):
    """A button that opens a page; without `filename` it is only its text."""
    return widget("ButtonWidget", name, {
        "rect": rect(x, y, width, height), **more, "textString": text, "textColor": color,
        "text/style": {"pointSize": size, "alignment": {"h": "center", "v": "center"}, "options": {"lineWrap": False}},
        "onClickMessage": f"PanelManager:OpenPanel:{NS}/{page}", "sound": "select"})


def side_view(kind, x, width, height, bar, children):
    """A side column's own scroll view, with a bar that shows only when the list is longer than the view."""
    return [widget("ScrollControllerWidget", f"{kind}Controller", {
                "rect": rect(bar, SIDE_TOP, 26, height), "upArrowFilepath": "", "downArrowFilepath": "",
                "hideOnDisable": True, "barFilepath": "PauseMenu\\VerticalIndicator", "viewName": f"{kind}View",
                "wheelScrollSound": "cursor_scroll_hd"}),
            widget("ScrollViewWidget", f"{kind}View", {
                "rect": rect(x, SIDE_TOP, width, height), "offViewSelectionOffset": 0,
                "scrollControllerName": f"{kind}Controller"}, children)]


def marker(name, y, width, height):
    """An invisible widget: when wiki.cpp gives it the focus, its scroll view brings it into view."""
    return widget("FocusableWidget", name, {"rect": rect(0, y, width, height)})


def tab_label(font, label):
    """(text, size) of a menu entry. A name that would shrink too far to read at 720p takes two lines, at the
    size two lines have room for in a tab."""
    width = TAB_WIDTH - 20
    size = font.fit(label, width, 30)
    if size >= 23:
        return label, size
    size = 22
    lines = font.wrap(label, width, size)
    while len(lines) > 2:
        size -= 1
        lines = font.wrap(label, width, size)
    return "\n".join(lines), size


def menu_list(font, every, current):
    """The groups of the menu, with the entries of the current page's group and the trees of its class."""
    x, y, column = 12, 0, Column(font)
    for title, entries in groups(every):
        # an alias entry does not open its group: the page it shows belongs to another one
        is_open = any(page.panel == current and place(page) == target
                      for target, _label, members in entries for page in members)
        text, first = title.upper(), entries[0][2][0].panel
        size = font.fit(text, TAB_WIDTH - 20, 34)
        if is_open:
            column.text(x, y, TAB_WIDTH, HEAD_HEIGHT, text, GOLD, size, "center")
            column.children[-1]["name"] = f"Head{title}"
        else:
            column.children.append(button(f"Head{title}", x, y, text, GOLD, size, first, TAB_WIDTH, HEAD_HEIGHT))
        column.box(x, y + HEAD_HEIGHT, TAB_WIDTH, 3, CRIMSON)
        y += HEAD_PITCH
        if not is_open:
            continue
        for target, label, members in entries:
            label, size = tab_label(font, plain(label))
            if all(page.panel != current for page in members):
                page = members[0].panel
                column.children.append(button(f"Go{page}", x, y, label, "$LightButtonTextColor", size, page, filename=TAB,
                                              hoveredFrame=1, pressedFrame=2, disabledFrame=3,
                                              textOffset={"x": 0, "y": -2}))
                y += TAB_PITCH
                continue
            trees = members if target in CLASS_PAGES else []
            column.children.append(marker("Current", y, TAB_WIDTH + x, TAB_HEIGHT + TREE_PITCH * len(trees)))
            column.children.append(image("Active", x, y, TAB, frame=4))
            column.text(x, y - 2, TAB_WIDTH, TAB_HEIGHT, label, LIGHT, size, "center")
            y += TAB_HEIGHT
            for tree in trees:
                label = plain(tree.label)
                size = font.fit(label, TAB_WIDTH - 20, 28)
                if tree.panel == current:
                    column.text(x, y, TAB_WIDTH, TREE_PITCH, label, GOLD, size, "center")
                else:
                    column.children.append(button(f"Tree{tree.panel}", x, y, label, WHITE, size, tree.panel, TAB_WIDTH,
                                                  TREE_PITCH))
                y += TREE_PITCH
            y += TAB_PITCH - TAB_HEIGHT
        y += GROUP_GAP
    return column.children


def menu(font, every, current, imported):
    column = Column(font)
    column.text(0, 60, MENU_WIDTH, 60, "pd2rX Wiki", GOLD, 40, "center")
    footer = [*CREDITS, *(TEXT_CREDIT if imported else ())]
    foot = HEIGHT - 50 - FOOTER_PITCH * len(footer)
    for i, line in enumerate(footer):
        column.line(20, foot + FOOTER_PITCH * i, MENU_WIDTH - 40, line, LIGHT, FOOTER_SIZE, "center")
    return column.children + side_view("Menu", 36, 357, foot - 20 - SIDE_TOP, 396, menu_list(font, every, current))


def contents(font, page):
    """The page's sections as one list from the top; each entry opens its section (`/<n>`, see wiki.cpp)."""
    head, rows = Column(font), Column(font)
    head.text(0, 60, CONTENTS_WIDTH, 60, "Contents", GOLD, 36, "center")
    for i, (label, _top) in enumerate(page.column.marks):
        top = i * CONTENTS_PITCH
        rows.box(0, top + 20, 22, 4, CRIMSON)
        rows.line(38, top, 350, label, LIGHT, 28)
        # a button centers its own text, so it lies empty over the line
        rows.children.append(widget("ButtonWidget", f"Jump{i}", {
            "rect": rect(0, top, 392, CONTENTS_PITCH), "sound": "select",
            "onClickMessage": f"PanelManager:OpenPanel:{NS}/{page.panel}/{i}"}))
    return head.children + side_view("Contents", 34, 392, HEIGHT - SIDE_TOP - 60, 434, rows.children)


def panel(font, every, index, imported):
    """One page as a whole panel: a panel cannot include another layout, so each repeats the frame."""
    name, title, column = every[index].panel, every[index].title, every[index].column
    total = column.y + 30
    column.text(10, total, 10, 4, "", WHITE, 20)  # gives the scroll view its bottom margin
    # as tall as the view, so the section's top lands at the view's top; none reaches below the text, which would add room
    markers = [marker(f"S{i}", max(0, min(round(top), round(total) + 4 - VIEW)), TEXT_WIDTH, VIEW)
               for i, (_label, top) in enumerate(column.marks)]
    middle = Column(font)
    middle.children.append(image("PageFrame", 0, 0, "panel/pd2rx/lightning/settings/padbackground"))
    middle.line(0, 45, PAGE_WIDTH, title, GOLD, 50, "center")
    middle.children += [
        image("Divider", (PAGE_WIDTH - 1663) / 2, 146, "PauseMenu\\Divider"),
        image("ScrollBarBackground", PAGE_WIDTH - 76, BAR_TOP, "PauseMenu\\VerticalScroll"),
        widget("ScrollControllerWidget", "ScrollController", {
            "rect": rect(PAGE_WIDTH - 76, BAR_TOP, 36, BAR), "upArrowFilepath": "", "downArrowFilepath": "",
            "barFilepath": "PauseMenu\\VerticalIndicator", "viewName": "ScrollView",
            "wheelScrollSound": "cursor_scroll_hd"}),
        widget("ScrollViewWidget", "ScrollView", {
            "rect": rect(44, VIEW_TOP, PAGE_WIDTH - 136, VIEW), "scrollControllerName": "ScrollController",
            "offViewSelectionOffset": 0}, markers + column.children)]
    close = widget("ButtonWidget", "CloseButton", {
        "rect": rect(CONTENTS_WIDTH - 82, 8), "filename": "panel/pd2rx/lightning/settings/close", "hoveredFrame": 3,
        "onClickMessage": f"PanelManager:ClosePanel:{NS}/{name}", "tooltipString": "@strClose",
        "sound": "cursor_close_window_hd", "acceptsEscKeyEverywhere": True})
    side = contents(font, every[index])
    frame = lambda kind: image(f"{kind.title()}Frame", 0, 0, f"panel/pd2rx/wiki/{kind}")  # noqa: E731
    columns = [widget("Widget", "Menu", {"rect": rect(0, 0)}, [frame("menu"), *menu(font, every, name, imported)]),
               widget("Widget", "PageArea", {"rect": rect(MENU_WIDTH, 0)}, middle.children),
               widget("Widget", "ContentsArea", {"rect": rect(MENU_WIDTH + PAGE_WIDTH, 0)},
                      [frame("contents"), *side, close])]
    whole = widget("Widget", "Wiki", {"rect": rect(-(MENU_WIDTH + PAGE_WIDTH + CONTENTS_WIDTH) / 2, -HEIGHT / 2),
                                      "anchor": {"x": 0.5, "y": 0.5}}, columns)
    shade = widget("RectangleWidget", "Background", {"fitToScreen": True, "color": [0.0, 0.0, 0.0, 0.85]},
                   [widget("ClickCatcherWidget", "catcher", {"fitToParent": True})])
    return widget("Panel", f"{NS}/{name}", {"priority": 9003, "fitToParent": True}, [shade, whole])
