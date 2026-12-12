"""Builds the 2.0.0 Workshop preview (512x512) from a 1280x720 file select screenshot with the tabs.

  python tools/make_preview_v2.py <game resources> [screenshot] [output]
"""
import os
import sys

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.dirname(here)
res = sys.argv[1]
src = sys.argv[2] if len(sys.argv) > 2 else os.path.join(root, 'assets', 'file_select_tabs.png')
out = sys.argv[3] if len(sys.argv) > 3 else os.path.join(root, 'workshop', 'proposals', 'preview_v2.png')

# Fonts, frame and paper background: the helpers of the 1.x script (everything before its first picture).
helpers = open(os.path.join(here, 'make_previews.py'), encoding='utf-8').read().split('# --- A:')[0]
helpers = helpers.replace('os.makedirs(OUT, exist_ok=True)', '')
sys.argv = ['make_previews', res, '', '']
exec(helpers)

shot = Image.open(src).convert('RGBA')
img = paper_bg()
up.draw(img, 'MORE SAVE SLOTS', 256, 18, 3, RED, outline=(255, 255, 255, 255), max_width=468)
card = framed(shot, 464)
img.alpha_composite(card, (256 - card.width // 2 + 4, 70))
tabs = framed(shot.crop((44, 8, 462, 64)), 418, tilt=-2)   # close-up of one card's tabs
img.alpha_composite(tabs, (256 - tabs.width // 2 + 4, 328))
tm.draw(img, '3 save files for each slot', 256, 402, 2, INK, shadow=False, max_width=480)
tm.draw(img, 'No REPENTOGON needed', 256, 444, 1, INK, shadow=False)
up.draw(img, 'INSTALL IT FROM GITHUB', 256, 480, 1, RED, shadow=False)
img.convert('RGB').save(out)
print('ok:', out)
