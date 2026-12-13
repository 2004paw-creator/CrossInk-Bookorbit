#!/usr/bin/env python3
"""Renders the chess piece sprites: python3 scripts/gen_chess_pieces.py src/games/ChessPieces.h [preview.png]"""
import sys
from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageChops
S=48
font=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', 46)
WHITE={'K':'♔','Q':'♕','R':'♖','B':'♗','N':'♘','P':'♙'}
BLACK={'K':'♚','Q':'♛','R':'♜','B':'♝','N':'♞','P':'♟'}
def render(ch):
    im=Image.new('L',(96,96),0); d=ImageDraw.Draw(im); d.text((48,50),ch,font=font,fill=255,anchor='mm'); return im
def bbox_union(ims):
    bb=None
    for im in ims:
        b=im.getbbox()
        bb=b if bb is None else (min(bb[0],b[0]),min(bb[1],b[1]),max(bb[2],b[2]),max(bb[3],b[3]))
    return bb
def fill_holes(mask):
    # mask: 1-bit 'L' image 0/255. flood from border.
    w,h=mask.size; inv=Image.new('L',(w+2,h+2),0); inv.paste(mask,(1,1))
    ImageDraw.floodfill(inv,(0,0),128)
    out=inv.crop((1,1,w+1,h+1)).point(lambda v:0 if v==128 else 255)
    return out
def thr(im,t=110): return im.point(lambda v:255 if v>=t else 0)
planes={}
for t in 'PNBRQK':
    w=thr(render(WHITE[t]),60); b=thr(render(BLACK[t]))
    sil=fill_holes(b.copy())
    bb=bbox_union([sil])
    cx=(bb[0]+bb[2])//2; bottom=bb[3]
    def place(im):
        out=Image.new('L',(S,S),0)
        out.paste(im.crop((cx-S//2, bottom-S+2, cx+S//2, bottom+2)),(0,0)); return out
    wi=place(w); bi=place(b); si=place(sil)
    halo=si.filter(ImageFilter.MaxFilter(3))
    planes[('w',t)]=(halo, wi)       # paper, ink
    planes[('b',t)]=(halo, bi)
# preview on a light/dark checker
prev=Image.new('L',(6*56,4*56),255)
for row,(c,shade) in enumerate([('w',255),('w',160),('b',255),('b',160)]):
    for col,t in enumerate('KQRBNP'):
        x,y=col*56,row*56
        sq=Image.new('L',(56,56),shade if (col+row)%2==0 else (160 if shade==255 else 255))
        paper,ink=planes[(c,t)]
        tile=sq.copy()
        tile.paste(255,(4,4),paper); tile.paste(0,(4,4),ink)
        prev.paste(tile,(x,y))
if len(sys.argv) > 2:  # optional preview image
    prev.resize((prev.width*2,prev.height*2),Image.NEAREST).save(sys.argv[2])
# emit header
def bits(im):
    px=im.load(); out=[]
    for y in range(S):
        for xb in range(0,S,8):
            v=0
            for k in range(8):
                if px[xb+k,y]: v|=0x80>>k
            out.append(v)
    return out
lines=['#pragma once','','// Chess piece bitmaps, 48x48, 1 bit per pixel, MSB first, rows top to bottom.','// Rendered from the chess symbols in DejaVu Sans (Bitstream Vera licence,','// free to modify and redistribute) by scripts/gen_chess_pieces.py.','// For each piece: paper = pixels drawn white (silhouette plus a 1 px halo),','// ink = pixels drawn black.','','#include <cstdint>','','namespace games::chess::sprites {','','constexpr int SIZE = 48;','constexpr int BYTES = SIZE * SIZE / 8;','','// Index: [color 0 white / 1 black][type 1..6 - 1][0 paper / 1 ink]','// clang-format off','static const uint8_t PIECES[2][6][2][BYTES] = {']
for c in 'wb':
    lines.append('  {')
    for t in 'PNBRQK':
        paper,ink=planes[(c,t)]
        lines.append('    {  // %s %s'%('white' if c=='w' else 'black', t))
        for pl in (paper,ink):
            b=bits(pl); lines.append('      {'+','.join('0x%02x'%v for v in b)+'},')
        lines.append('    },')
    lines.append('  },')
lines+=['};','// clang-format on','','}  // namespace games::chess::sprites','']
open(sys.argv[1],'w').write('\n'.join(lines))
