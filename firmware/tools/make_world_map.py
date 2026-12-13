# Turns Natural Earth's land outlines into alarm_clock/world_map.h, the map the
# "World" clock theme draws: 320 x 160 pixels, one byte per pixel saying how
# much of that pixel is land (0 = sea, 255 = land), with smooth coastlines.
#
#   python make_world_map.py
#
# The outlines come from ne_110m_land.geojson next to this script: Natural
# Earth, public domain (naturalearthdata.com).
import json
import os
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, 'ne_110m_land.geojson')
OUT = os.path.join(HERE, '..', 'alarm_clock', 'world_map.h')
W, H, K = 320, 160, 4                        # map size; drawn K times larger first, for smooth edges


def ring_to_xy(ring):
    return [((lon + 180) / 360 * W * K, (90 - lat) / 180 * H * K) for lon, lat in ring]


def main():
    data = json.load(open(SRC, encoding='utf-8'))
    big = Image.new('L', (W * K, H * K), 0)
    draw = ImageDraw.Draw(big)
    for feature in data['features']:
        geom = feature['geometry']
        polys = [geom['coordinates']] if geom['type'] == 'Polygon' else geom['coordinates']
        for poly in polys:
            draw.polygon(ring_to_xy(poly[0]), fill=255)            # outer edge
            for hole in poly[1:]:                                   # lakes and inland seas
                draw.polygon(ring_to_xy(hole), fill=0)
    small = big.resize((W, H), Image.BOX)
    values = list(small.getdata())
    lines = [', '.join('%d' % v for v in values[i:i + 32]) for i in range(0, len(values), 32)]
    with open(OUT, 'w', newline='\n') as f:
        f.write('// Made by tools/make_world_map.py from Natural Earth (public domain)\n#pragma once\n')
        f.write('#define WORLD_W %d\n#define WORLD_H %d\n' % (W, H))
        f.write('static const uint8_t WORLD_LAND[] PROGMEM = {\n  %s\n};\n' % ',\n  '.join(lines))
    small.save(os.path.join(HERE, 'world_map_preview.png'))
    print('wrote', os.path.normpath(OUT), '(%d bytes)' % len(values))


main()
