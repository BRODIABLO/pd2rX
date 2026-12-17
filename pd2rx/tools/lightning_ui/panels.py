"""Build inventory, waypoints, character and shared panels from a verified pre-R2 tree."""
import argparse
from pathlib import Path
import shutil
import struct
import numpy as np
from PIL import Image, ImageDraw, ImageEnhance, ImageOps
from r2 import panel, stone, frame, PACK

UI = Path('files/data/hd/global/ui')
LAY = Path('files/data/global/ui/layouts')
L = 'panel/pd2rx/lightning/'
P = 'panel/pd2r/'
G = 'ProjectMenu/'
C = 'controller/panel/'
R = Image.Resampling.LANCZOS


def load(path):
    data = path.read_bytes()
    tag, _, fw, w, h, _, n, _, _, size, fmt = struct.unpack('<4sHH8I', data[:40])
    assert tag in (b'SpA1', b'SPa1') and (size, fmt) in [(0, 0), (w*h*4, 4)], path
    return data, Image.frombytes('RGBA', (w, h), data[40:40+w*h*4]), fw, n


def paste(src, out, rect):
    out.paste(src.crop(rect), rect[:2])


def relief(src, out, rect, upward=False, threshold=4):
    """Separate the existing warm engraving from its backing before registration."""
    old = src.crop(rect)
    a = np.array(old)
    r, g, b = a[:, :, :3].astype(np.int16).transpose(2, 0, 1)
    a[:, :, 3] = np.minimum(a[:, :, 3], np.clip((r-b-threshold)*42, 0, 255))
    layer = Image.fromarray(a)
    if upward:
        layer = layer.transpose(Image.Transpose.FLIP_TOP_BOTTOM)
    out.alpha_composite(layer, rect[:2])


def rule(out, y, inset=32):
    # The donor's own structural divider, centered at native density.
    donor = Image.open(PACK/'donors/frame/fine-trim-source.png').convert('RGBA')
    width = min(560, out.width-2*inset)
    line = donor.crop((876-width//2, 188, 876+(width+1)//2, 201))
    ImageDraw.Draw(out).line((inset, y, out.width-1-inset, y), fill=(83, 66, 43))
    a = np.array(line)
    a[:, :, 3] = np.clip((a[:, :, 0].astype(int)-a[:, :, 2]-4)*15, 0, 255)
    out.alpha_composite(Image.fromarray(a), ((out.width-width)//2, y-6))


def recess(out, box, scale=.35, shade=60):
    x, y, r, b = box
    out.alpha_composite(Image.new('RGBA', (r-x,b-y), (0,0,0,shade)), (x,y))
    out.alpha_composite(frame((r-x,b-y), scale), (x,y))


def gear(src, pad, merc):
    w, h = src.size
    if pad and not merc:
        # An equipment cutout sheet over the passive inventory shell.
        out = src.copy()
        out.paste((0,0,0,0), (0,1640,w,h))
        # Parent's center anchor gives (196,43) in inventory coordinates.
        # The native 317 x 44 hit rect and 45 px coin share this inset.
        out.alpha_composite(panel((343,70), .36), (342,1670))
        return out
    scale = 1/.9 if pad else 1
    out = stone(src.size)
    # Retain isolated equipment wells, radial bosses and the actual grid at full HD.
    if pad:
        boxes = [(556,59,196,196),(556,281,196,294),(173,186,196,392),
                 (943,188,196,392),(173,603,196,196),(943,601,196,196),
                 (555,601,196,98),(409,603,98,98),(800,221,98,98),(806,603,98,98)]
    else:
        boxes = [(482,185,196,196),(482,428,196,294),(108,232,196,392),
                 (860,232,196,392),(107,672,196,196),(859,672,196,196),
                 (718,353,98,98),(344,770,98,98),(718,770,98,98),(483,769,196,98)]
    for x,y,dx,dy in boxes:
        if dx:
            paste(src, out, (x-4,y-4,x+dx+4,y+4+dy+(11 if dy>=294 else 0)))
    if not pad:
        for x in (16, w-107):
            relief(src,out,(x,161,x+91,241))
        rule(out,152)
    else:
        for x in (17,w-105):
            relief(src,out,(x,17,x+88,96))
    if merc:
        mid = w//2
        y = 834 if pad else 886
        relief(src,out,(mid-136,y,mid+136,y+22),True)
        for x0,x1 in [(mid-440,mid-136),(mid+136,mid+440)]:
            ImageDraw.Draw(out).line((x0,y+19,x1,y+19), (100,79,51))
        relief(src,out,(35,940,w-35,h-32))
    else:
        # The two top tabs are baked into the accepted inventory shell.
        paste(src,out,(247,52,930,134))
        paste(src,out,(105,181,309,234))
        paste(src,out,(855,181,1061,234))
        paste(src,out,(93,897,1073,1681))
        # Restore the original 27 px donor without ever stretching the crest to rail width.
        crest=Image.open(PACK/'donors/ornaments/grid-crest-h27.png').convert('RGBA')
        assert crest.height == 27
        out.alpha_composite(crest,(93+(980-crest.width)//2,870))
        paste(src,out,(93,896,1073,897))
        relief(src,out,(453,1681,714,1702),True)
        # Clear the horn over the right of the previous bar. Leave the bottom grid intact.
        recess(out,(220,1704,580,1768),.32,110)
    out.alpha_composite(frame(out.size,scale))
    return out


def stats(src,pad):
    w,h = src.size
    out = stone(src.size)
    # Isolate the original undimmed metal. Retain the lines and rosettes in place.
    k = 1270 if pad else 1354
    relief(src,out,(20,20,w-20,k),threshold=2)
    relief(src,out,(20,k,w-20,k+19),True,2)
    relief(src,out,(20,k+19,w-20,h-20),threshold=2)
    out.alpha_composite(frame(out.size))
    return out


def row(src,key,index,symbol):
    """Retain native waypoint symbols while removing all rectangular row material."""
    w,h=src.size
    pad = w>1000
    cx,cy = (98,71) if pad else (91,66)
    active = key in ('waypoints_button_active','waypointcurrent')
    locked = key in ('waypoints_button_disabled','waypointunselectable')
    opacity = (10,20)[index] if locked else (46,82,61)[index] if active else (10,61,42)[index]
    out=Image.new('RGBA',src.size,(93,68,36,opacity) if not locked else (0,0,0,opacity))
    a=np.array(src)
    r,g,b=a[:,:,:3].astype(int).transpose(2,0,1)
    y,x=np.ogrid[:h,:w]
    radius=np.hypot(x-cx,y-cy)
    mask=radius < (67 if pad else 61)
    if active:
        # Retain native cyan values and antialiasing. The halo falls off radially.
        halo=np.zeros_like(a)
        halo[:,:,:3]=(34,99,184)
        halo[:,:,3]=np.rint(112*np.maximum(0,1-radius/69)**1.2)
        out.alpha_composite(Image.fromarray(halo))
        alpha=np.clip((b-r-15)*5,0,255)
        a[:,:,3]=np.where(mask,np.minimum(a[:,:,3],alpha),0)
    elif not locked:
        # The grey slab obscures part of the stamped icon. Use the same spokes
        # from the native current-waypoint atlas in muted (non-active) metal.
        value=np.array(symbol.crop((0,0,w,h)).getchannel('B')).astype(int)
        glyph=np.clip((value-112)*3,0,160 if index else 118)
        a[:,:,3]=np.where(mask,glyph,0)
        a[:,:,:3]=(148,124,83)
    else:
        a[:,:,3]=0
    out.alpha_composite(Image.fromarray(a))
    d=ImageDraw.Draw(out)
    strength=(65 if locked else 190 if index or active else 118)
    d.line((0,h-3,w-1,h-3),fill=(154,122,78,strength),width=2)
    if active or (index and not locked):
        d.line((1,2,1,h-3),fill=(191,148,82,215),width=2)
    return out


def tab(src,index):
    w,h=src.size
    overhang=13 if h<100 else 21
    body=(w,h-overhang)
    out=Image.new('RGBA',src.size)
    plate=panel(body,.32)
    if index==0:
        plate.alpha_composite(Image.new('RGBA',body,(131,97,46,41)))
    out.paste(plate)
    if index==0:
        # Keep only the active blue jewel and the native notched tip.
        x=w//2
        y=h-overhang
        pts=[(x-overhang-7,y-1),(x,y-overhang-8),(x+overhang+7,y-1),(x,h-1)]
        mask=Image.new('L',src.size)
        ImageDraw.Draw(mask).polygon(pts,255)
        out.paste(src,mask=mask)
    return out


def service(src,key,pad):
    w,h=src.size
    out=stone(src.size)
    if 'vendor' in key:
        grid=(151,44,1153,1046) if pad else (78,222,1084,1228)
        paste(src,out,grid)
        paste(src,out,(grid[0],1065 if pad else 1234,grid[2],1288 if pad else 1442))
        if not pad: rule(out,137)
    elif 'cube' in key:
        # Keep the upright native Cube socket and exact item cells.
        mid=w//2
        top=45 if pad else 148
        relief(src,out,(85,top,w-85,h-80),threshold=6)
        y=444 if pad else 533
        paste(src,out,(mid-201,y-5,mid+201,y+401))
        if not pad: rule(out,137)
    elif key=='multiplayertrade_bg':
        rule(out,136)
        for y in (321,816):
            paste(src,out,(89,y-3,1077,y+396))
        for y in (193,1265):
            for x,r in ((204,684),(695,1052)):
                recess(out,(x,y,r,y+83))
    else:
        rule(out,135)
        if key=='tcp_ip_panelbg':rule(out,1000)
    out.alpha_composite(frame(src.size))
    return out


def compose(name,src,i,symbol=None):
    key=name.split('/')[-1]
    pad = name.startswith('controller/') or 'controller' in name
    w,h=src.size
    if key in ('inventorybg','inventorybg_classic','inventory_classic_background','inventory_background','hireling_background','hireling_controller_background'):
        return gear(src,pad,'hireling' in key)
    if key in ('character_sheet_character_background','pad_charactersheet_v2_charactersheet_bg'):
        return stats(src,'pad_' in key)
    if key in ('waypointsbg','waypoints_base'):
        out=panel(src.size)
        if not pad:rule(out,140)
        return out
    if key=='waypoints_overlay':
        return Image.new('RGBA',src.size)
    if 'waypoint' in key:
        return tab(src,i) if key.startswith(('waypoints_tab', 'waypointstab')) else row(src,key,i,symbol)
    if key=='mainpanelbg':
        # Centered and split panels own their trim. Replace the common grey backing.
        out=stone(src.size)
        out.putalpha(src.getchannel('A'))
        return out
    if key.startswith('pad_charactersheet') and key.endswith('inset'):
        return Image.new('RGBA',src.size,(0,0,0,26))
    if key in ('FrontEnd_DifficultyModal','DifficultyHeading'):
        whole=panel((544,535))
        return whole.crop((0,78,544,535) if h==457 else (0,0,544,78))
    if key in ('MainMenuL_R','MainMenuR_R','MainMenuBG_R'):
        box=src.getbbox()
        out=Image.new('RGBA',src.size)
        plate=panel((box[2]-box[0],box[3]-box[1]),.43 if key=='MainMenuBG_R' else 1)
        for pos in {'MainMenuL_R':[424],'MainMenuR_R':[115,1830],'MainMenuBG_R':[]}[key]:
            rule(plate,pos)
        out.paste(plate,box[:2])
        out.putalpha(src.getchannel('A'))
        return out
    if key in ('frontend_plugin','frontend_plugin_side'):
        # Keep the indicator and its separate selected-state overdraw.
        out=panel(src.size,.48) if key=='frontend_plugin' else Image.new('RGBA',src.size)
        if key=='frontend_plugin':
            rule(out,74,60)
        else:
            out=ImageOps.colorize(src.convert('L'),'#090704','#ffdd99').convert('RGBA')
            out.putalpha(src.getchannel('A'))
        box=(10,100,54,150)
        tile=src.crop(box)
        mask=Image.new('L',tile.size)
        ImageDraw.Draw(mask).ellipse((4,6,39,43),fill=255)
        out.paste(tile,box[:2],mask)
        return out
    if key in ('cinematicsbtn','frontend_buttonmed','chronicle_tabs'):
        gain=(.82,1.58)[i] if key=='chronicle_tabs' else (1.15,.82,.5,1.73)[i]
        out=ImageEnhance.Brightness(panel(src.size,.42)).enhance(gain)
        if key!='chronicle_tabs':
            # Both native blue end jewels retain their exact state, disabled included.
            for x in ((28,441) if key=='frontend_buttonmed' else (33,w-34)):
                box=(x-23,h//2-23,x+23,h//2+23)
                tile=src.crop(box)
                y,x0=np.ogrid[:46,:46]
                mask=Image.fromarray(np.clip((21-np.hypot(x0-23,y-22))*55,0,255).astype('uint8'))
                out.paste(tile,box[:2],mask)
        out.putalpha(src.getchannel('A'))
        return out
    if key=='cinematics_hover':
        out=ImageOps.colorize(src.convert('L'),'#301a0b','#fff0bf').convert('RGBA')
        out.putalpha(src.getchannel('A'))
        return out
    if key=='modal_no_title_bg':
        return panel(src.size)
    if key in ('tcp_ip_addressbox','tcp_ip_textentry'):
        margin=7 if key.endswith('box') else 11
        out=Image.new('RGBA',src.size)
        out.paste((0,0,0,136),(margin,margin,w-margin,h-margin))
        out.alpha_composite(frame((w-2*margin,h-2*margin),.37),(margin,margin))
        return out
    if key=='frontend_rightpanel':
        out=panel(src.size)
        rule(out,1790)
        return out
    if key=='tooltipborder':
        # Native nine-tile order, confirmed from the existing caps.
        o=frame((144,144),.62)
        xx,yy=i%3*48,i//3*48
        return o.crop((xx,yy,xx+48,yy+48))
    if key.startswith('slot_') or key in ('footer_bg_progress','reward_bg_progress'):
        out=panel(src.size,.38)
        if i:
            out.alpha_composite(Image.new('RGBA',out.size,(139,105,54,48 if i==1 else 21)))
        if 'slot_list_item' in key:
            paste(src,out,(12,12,155,170))
        if 'divider' in key or 'golddeco' in key:relief(src,out,(12,10,w-12,h-10))
        out.putalpha(src.getchannel('A'))
        return out
    return service(src,key,pad)


def names():
    yield from ['frontend/hd/final/cinematics/cinematicsbg','frontend/hd/final/cinematics/cinematicsbtn',
                'controller/hoverimages/cinematics_hover','frontend/hd/final/frontend_buttonmed',
                'panel/modals/modal_no_title_bg','panel/tcp_ip/tcp_ip_addressbox','panel/tcp_ip/tcp_ip_textentry',
                'panel/chronicle/chronicle_tabs']
    yield from [P+s for s in ('inventory_background','inventory_classic_background','hireling_background','hireling_controller_background')]
    yield from [C+'pd2r/inventorybg'+s for s in ('','_classic')]
    yield from [L+s for s in ('character_sheet_character_background','pad_charactersheet_v2_charactersheet_bg','advancedcharactersheet_advancedcharactersheet_bg','pad_charactersheet_v2_charactersheet_inset','pad_charactersheet_v2_charactersheet_basestatinset','pad_charactersheet_v2_charactersheet_resistanceinset')]
    yield from [G+s for s in ('FrontEnd_DifficultyModal','DifficultyHeading','MainMenuL_R','MainMenuR_R','MainMenuBG_R')]
    yield from ['panel/waypoints/waypoints_'+s for s in ('base','button','button_active','button_disabled','overlay','tab','tab_original')]
    yield from [C+'waypoints/v2/waypoint'+s for s in ('current','sbg','selectable','stab','stab_classic','unselectable')]
    yield from ['panel/panel_bg','panel/tcp_ip/tcp_ip_panelbg','panel/tooltipborder/tooltipborder','panel/trade/multiplayertrade_bg','panel/horadric_cube/horadriccube_bg',C+'horadriccube/v2/horadriccubebg',C+'mainpanelbg']
    for prefix in ('panel/vendors/',C+'vendor/v2/'):
        yield prefix+'vendorforge_bg'
        yield prefix+'vendorshop_bg'
    yield from ['frontend/hd/final/frontend_'+s for s in ('plugin','plugin_side','rightpanel')]
    yield from ['panel/chronicle/'+s for s in ('chronicle_rewardsmenu_bg','slot_reward','footer_bg_progress','reward_bg_progress','slot_list_item','slot_list_item_divider','slot_list_item_divider_xl','slot_list_item_xl','slot_list_long','slot_list_medium','slot_list_small','slot_list_small_golddeco')]


def start(width, fw, n, i):
    if n==1:
        return 0
    # Stock atlas alignment has guard pixels on the outside for some resources.
    if n==9:
        return i*(fw+2)
    if width in (5764,2884,1888,948):
        return i*(fw+2)
    return round((width-fw)*i/(n-1))


def main():
    parser=argparse.ArgumentParser()
    for arg in ('before','native','out'):
        parser.add_argument('--'+arg, type=Path, required=True)
    args=parser.parse_args()
    symbol = {False:load(args.before/UI/'panel/waypoints/waypoints_button_active.sprite')[1],
              True:load(args.before/UI/'controller/panel/waypoints/v2/waypointcurrent.sprite')[1]}
    for name in names():
        for low in (False,True):
            rel=UI/(name+('.lowend' if low else '')+'.sprite')
            path=args.before/rel
            if not path.exists() or name.endswith(('frontend_buttonmed','frontend_plugin','frontend_plugin_side')):
                path=args.native/rel.relative_to('files/data')
            raw,atlas,fw,n=load(path)
            if not low:frames=[]
            for i in range(n):
                x=start(atlas.width,fw,n,i)
                box=(x,0,x+fw,atlas.height)
                if not low:frames.append(compose(name,atlas.crop(box),i,symbol[name.startswith('controller/')]))
                tile=frames[i]
                if low:tile=tile.resize((fw,atlas.height),R)
                assert tile.size==(fw,atlas.height)
                atlas.paste(tile,box[:2])
            dst=args.out/rel
            dst.parent.mkdir(parents=True,exist_ok=True)
            payload=atlas.tobytes()
            dst.write_bytes(raw[:40]+payload+raw[40+len(payload):])
            assert len(dst.read_bytes())==len(raw)
    # The inherited pad inventory background is a transparent sheet of slots.
    # Its top slot starts only three pixels below the sheet edge. Frame the
    # parent instead, without clipping any equipment or changing any hit box.
    shell=panel((1120,1878),1/.79)
    for suffix,art in [('',shell),('.lowend',shell.resize((560,939),R))]:
        w,h=art.size
        head=struct.pack('<4sHH8I',b'SpA1',31,w,w,h,0,1,0,0,w*h*4,4)
        dst=args.out/UI/(L+'inventory_shell'+suffix+'.sprite')
        dst.write_bytes(head+art.tobytes())
    for prefix, replacements in [
        ('', [('487, "y": 1714','305, "y": 1712'), ('429, "y": 1713','247, "y": 1711')]),
        ('controller/', [('605, "y": 1726','605, "y": 1724')])
    ]:
        rel=LAY/prefix/'playerinventoryoriginallayouthd.json'
        raw=(args.before/rel).read_bytes()
        for a,b in replacements:
            assert raw.count(a.encode())==1
            raw=raw.replace(a.encode(),b.encode())
        if prefix:
            bg=b'            "type": "ImageWidget", "name": "background",'
            assert raw.count(bg)==1
            newline=b'\r\n' if b'\r\n' in raw else b'\n'
            layer=newline.join([b'            "type": "ImageWidget", "name": "InventoryStone",',
                b'            "fields": {',
                b'                "rect": { "x": 144, "y": 0 },',
                b'                "filename": "panel/pd2rx/lightning/inventory_shell"',
                b'            }', b'        },', b'        {', bg])
            raw=raw.replace(bg,layer)
        (args.out/rel).parent.mkdir(parents=True,exist_ok=True)
        (args.out/rel).write_bytes(raw)
    # Derived HD layouts enumerate their inherited children by name. Include
    # passive images explicitly and retain the native selection/back legends.
    rel=LAY/'controller/playerinventoryexpansionlayouthd.json'
    b=(args.before/rel).read_bytes()
    bg=b'            "type": "ImageWidget", "name": "background",'
    assert b.count(bg)==1
    newline=b'\r\n' if b'\r\n' in b else b'\n'
    (args.out/rel).write_bytes(b.replace(bg,newline.join([
        b'            "type": "ImageWidget", "name": "InventoryStone"',
        b'        },', b'        {',bg])))
    rel=LAY/'controller/confirmationmodalhd.json'
    b=(args.native/rel.relative_to('files/data')).read_bytes()
    prompt=b'                    "type": "TextBoxWidget", "name": "Prompt",'
    assert b.count(prompt)==1
    newline=b'\r\n' if b'\r\n' in b else b'\n'
    (args.out/rel).write_bytes(b.replace(prompt,newline.join([
        b'                    "type": "ImageWidget", "name": "QuitIllustration"',
        b'                },', b'                {',prompt])))
    rel=LAY/'npcdialogpanelhd.json'
    b=(args.native/rel.relative_to('files/data')).read_bytes()
    key=br'PANEL\\Modals\\Modal_Button'
    assert b.count(key)==1
    (args.out/rel).write_bytes(b.replace(key,b'panel/pd2rx/lightning/settings/modalbutton'))
    rel=LAY/'chroniclepanelhd.json'
    b=(args.native/rel.relative_to('files/data')).read_bytes()
    key=b'Controller/Panel/Options/Panel_Options_BG'
    assert b.count(key)==1
    (args.out/rel).write_bytes(b.replace(key,b'panel/pd2rx/lightning/settings/innerclear'))
    # Native consumers outside Settings use identical modal and toggle state maps.
    for src,alias in [('modalbutton','panel/modals/modalbutton'),('check','lobby/creategame/creategame_advancedcheckbox')]:
        for ext in ('.sprite','.lowend.sprite'):
            base=args.out/UI/(L+'settings/'+src+ext)
            dst=args.out/UI/(alias+ext)
            dst.parent.mkdir(parents=True,exist_ok=True)
            native=args.native/'hd/global/ui'/(alias+ext)
            assert base.read_bytes()[:40]==native.read_bytes()[:40]
            shutil.copyfile(base,dst)
    print('Compiled',len(list(names()))+3,'paired resources and six layouts.')


if __name__=='__main__':
    main()
