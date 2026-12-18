"""Regression checks for roster anchors, title layers, and horizontal rules."""
from pathlib import Path
import struct

from masters import source
from verify_options import jsonc, widgets

UI = Path("files/data/hd/global/ui")
LAY = Path("files/data/global/ui/layouts")
BUTTONS = (
    ("CreateCharacter", "FrontEndNavigation:ToCharacterCreate"),
    ("DeleteCharacter", "CharacterSelect:ShowDeleteCharacterModal"),
    ("ConvertCharacter", "CharacterSelect:ShowConvertCharacterModal"),
    ("TCP", "PanelManager:OpenPanel:D2RLoaderMultiplayerPanel"),
    ("D2RLoaderSettingsButton", "PanelManager:OpenPanel:D2RLoaderSettingsPanel"),
)


def fields(layout, key):
    match, = [n for n in widgets(layout) if n["name"] == key]
    return match["fields"]


def verify(root):
    layout = root/LAY
    roster = jsonc(layout/"characterselectpanelhd.json")
    menu = jsonc(layout/"mainmenupanelhd.json")
    base, = [w["fields"] for w in roster["children"] if w["name"]=="Background"]
    assert base["filename"] == "ProjectMenu/MainMenuR_R"
    assert roster["fields"]["anchor"]["x"] == 1 and base["rect"] == {"x":-651,"y":0}
    cover = fields(roster, "BackgroundCover")["rect"]
    assert cover == {"x":-75, "y":40}
    assert fields(roster,"PX9")["color"][-1] == 0
    assert not fields(menu,"Custom Divider")["visible"]
    for i, (name, message) in enumerate(BUTTONS):
        item = fields(roster if i<3 else menu,name)
        assert item["onClickMessage"] == message
        r = item["rect"]
        if i>=3:
            assert item["anchor"]["x"] == 1
        x = r["x"]+(cover["x"] if i<3 else 651)
        y = r["y"]+(cover["y"] if i<3 else 0)
        path = root/UI/(item["filename"].replace("\\","/")+".sprite")
        with path.open("rb") as file:
            fw, width, height = struct.unpack_from("<HII",file.read(40),6)
        scale = r.get("scale",1)
        assert (fw,height) == [(90,88),(92,88),(93,88),(117,116),(92,88)][i]
        assert abs(x+scale*fw/2 - (85+120*i)) <= .55
        assert y==1854 and y+scale*height<=1943
    ctl = jsonc(layout/"controller/characterselectpanelhd.json")
    focus = fields(ctl,"CreateCharacter")
    assert ctl["basedOn"]=="CharacterSelectPanelHD.json"
    assert sum(w["type"]=="ButtonLegendWidget" for w in widgets(ctl))==3
    assert focus["focusIndicatorOffset"]=={"x":-10,"y":-10}
    assert focus["focusIndicatorFilename"]=="panel/pd2rx/lightning/roster_create_focus"
    for ext, dimensions in ((".sprite",(110,110,108)),(".lowend.sprite",(55,55,54))):
        with (root/UI/(focus["focusIndicatorFilename"]+ext)).open("rb") as file:
            assert struct.unpack_from("<HII",file.read(40),6)==dimensions
    for name in ("mainmenubuttonribbonhd","pauselayouthd","pauselayoutgardenhd"):
        raw = (source(root, LAY/(name+".json"))).read_text(encoding="utf8")
        assert all(forbidden not in raw for forbidden in ("Logo_BottomFlame","PXFooterFlame","BottomFlames"))
        doc = jsonc(source(root, LAY/(name+".json")))
        mark, logo, glow, legend = [fields(doc,key) for key in ("ProjectWordmark","Logo","FullGlow","ResurrectedText")]
        assert logo["filename"]=="LogoAnimation/LogoAnimation" and glow["filename"]=="LogoAnimation/FullGlow_PC"
        assert legend["filename"]=="LogoAnimation/ResurrectedText"
        assert logo["fps"]==glow["fps"]==20 and mark["filename"]=="ProjectMenu/ProjectWordmark"
        scale = logo["rect"]["scale"]
        assert all(w["rect"]["scale"]==scale for w in (mark,glow,legend))
        assert abs((logo["rect"]["y"]-mark["rect"]["y"])/scale - 58)<1
    for mode, names in (("panel/waypoints/", ("waypoints_button", "waypoints_button_active", "waypoints_button_disabled")),
                        ("controller/panel/waypoints/v2/", ("waypointselectable","waypointcurrent","waypointunselectable"))):
        for j, name in enumerate(names):
            for ext, scale in ((".sprite",1),(".lowend.sprite",2)):
                data = (root/UI/(mode+name+ext)).read_bytes()
                fw,w,h,_,count = struct.unpack_from("<H4I",data,6)
                assert count == ((3,3,2) if mode.startswith("panel/") else (2,1,1))[j]
                for i in range(count):
                    x = round((w-fw)*i/max(1,count-1))
                    def pixel(dx,y):
                        p = 40+4*(w*y+x+dx)
                        return data[p:p+4]
                    # "selectable" used to match the tab renderer by mistake.
                    fill = pixel(fw//2,h//2)
                    assert fill[3]<100 and fill==pixel(16//scale,h//2), name
                    rail = max(pixel(fw//2,k)[3] for k in range(h-4,h))
                    assert rail >= (95 if scale==1 else 50) and rail > fill[3], name
                    if j==1:
                        assert max(pixel(dx,h//2)[2] for dx in range(63//scale,121//scale))>140
    return "Roster hit bounds, Create focus, three native logo stacks and 24 waypoint frames passed."
