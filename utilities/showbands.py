# Plot bandpass filter characteristics per MSGEQ7 chip
# Click on a chip in the legend to toggle display of filtes managed by that chip
# Copyright (c) 2026 by Carsten Emde <ce@ceek.de>
# Licensed under the terms of the MIT license

import json
import matplotlib.pyplot as plt
import numpy as np
import xml.etree.ElementTree as ET

frequenciesfilename = "../data/python-frequency-array.json"
try:
  frequenciesfile = open(frequenciesfilename)
except:
  print("Could not open frequencies file", frequenciesfilename)
  sys.exit(1)
frequencies = json.load(frequenciesfile)

chipnosfilename = "../data/python-chipno-array.json"
try:
  chipnosfile = open(chipnosfilename)
except:
  print("Could not open chipnos file", chipnosfilename)
  sys.exit(1)
chipnos = json.load(chipnosfile)

Q = 1.0
f = np.logspace(np.log10(10), np.log10(40000), 3000)
fig, ax = plt.subplots(figsize=(14, 7))
palette = plt.cm.tab10.colors
plotted_chips = set()

chipnos_lines = {chip: list() for chip in range(6)}

for f0, chip in zip(frequencies, chipnos):
  H = 1 / np.sqrt(1 + (Q * (f / f0 - f0 / f)) ** 2)
  gain_db = 20 * np.log10(H)

  label = f'Chip no. {chip}' if chip not in plotted_chips else None
  plotted_chips.add(chip)

  (line,) = ax.semilogx(
      f, gain_db, color=palette[chip], linewidth=1.5, alpha=0.85, label=label, gid="chip"+str(chip)+"_f"+str(f0)
  )
  chipnos_lines[chip].append(line)

ax.set_title(
    'Frequency characteristics of the band pass filters (click on chip no. in legend to toggle display)'
)
ax.set_xlabel('Frequency (Hz)')
ax.set_ylabel('Attenuation (dB)')
ax.set_xlim(10, 40000)
ax.set_ylim(-24, 2)
ax.grid(True, which='both', linestyle='-', alpha=0.3)

xticks = list((10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000, 40000))
xtick_labels = list(
    (str(t) if t < 1000 else f'{t // 1000}k' for t in xticks)
)
ax.set_xticks(xticks)
ax.set_xticklabels(xtick_labels)

yticks = list(range(0, -30, -6))
ax.set_yticks(yticks)

handles, labels = ax.get_legend_handles_labels()
sorted_pairs = sorted(zip(labels, handles), key=lambda pair: next(iter(pair)))
leg = ax.legend(
    list((h for _, h in sorted_pairs)),
    list((l for l, _ in sorted_pairs)),
    title='Chip no. (clickable)',
    loc='lower right',
    ncol=2,
    fancybox=True,
    shadow=True,
)

artist_to_chipnos = {}
for legline, leghandle, legtext, (label_text, _) in zip(
    leg.get_lines(), leg.legend_handles, leg.get_texts(), sorted_pairs
):
  chipno = int(label_text.removeprefix('Chip no. '))
  legline.set_picker(True)
  legline.set_pickradius(8)
  legtext.set_picker(True)
  artist_to_chipnos[legline] = (chipno, legline, legtext)
  artist_to_chipnos[legtext] = (chipno, legline, legtext)
  target_id = "chip" + str(chipno)
  leghandle.set_gid(f"leg_handle_{target_id}")
  legtext.set_gid(f"leg_text_{target_id}")

def on_pick(event):
  artist = event.artist
  if artist not in artist_to_chipnos:
    return

  chipno, legline, legtext = artist_to_chipnos[artist]
  lines = chipnos_lines[chipno]

  first_line = next(iter(lines))
  new_visible = not first_line.get_visible()
  for line in lines:
    line.set_visible(new_visible)

  alpha_val = 1.0 if new_visible else 0.25
  legline.set_alpha(alpha_val)
  legtext.set_alpha(alpha_val)

  fig.canvas.draw_idle()

fig.canvas.mpl_connect('pick_event', on_pick)

plt.tight_layout()
svgfilename = "../graphics/bandpasscurves.svg"
plt.savefig(svgfilename, format="svg")

# The following code is needed to toggle filter display per chip
# when the generated SVG file is rendered in a browser.
js_block = """
<script type="application/ecmascript"><![CDATA[
window.addEventListener("load", () => {
  const SVG_NS = "http://www.w3.org/2000/svg";
  const legTexts = document.querySelectorAll('[id^="leg_text_"]');
  
  legTexts.forEach(textEl => {
    const groupPrefix = textEl.id.replace("leg_text_", "");
    const plotEls = document.querySelectorAll(`[id^="${groupPrefix}"]`);
    const handleEl = document.getElementById("leg_handle_" + groupPrefix);
    
    const textBox = textEl.getBBox();
    let minX = textBox.x;
    let minY = textBox.y;
    let maxX = textBox.x + textBox.width;
    let maxY = textBox.y + textBox.height;
    
    if (handleEl) {
      const handleBox = handleEl.getBBox();
      minX = Math.min(minX, handleBox.x);
      minY = Math.min(minY, handleBox.y);
      maxX = Math.max(maxX, handleBox.x + handleBox.width);
      maxY = Math.max(maxY, handleBox.y + handleBox.height);
    }
    
    const pad = 3;
    const hitRect = document.createElementNS(SVG_NS, "rect");
    hitRect.setAttribute("x", minX - pad);
    hitRect.setAttribute("y", minY - pad);
    hitRect.setAttribute("width", (maxX - minX) + pad * 2);
    hitRect.setAttribute("height", (maxY - minY) + pad * 2);
    hitRect.setAttribute("fill", "transparent");
    hitRect.setAttribute("pointer-events", "all");
    hitRect.style.cursor = "pointer";
    
    textEl.parentNode.appendChild(hitRect);
    
    hitRect.addEventListener("click", () => {
      if (plotEls.length === 0) return;
      
      const isHidden = plotEls[0].style.display === "none";
      const nextDisplay = isHidden ? "inline" : "none";
      const nextOpacity = isHidden ? "1.0" : "0.35";
      
      plotEls.forEach(el => {
        el.style.display = nextDisplay;
      });
      
      textEl.style.opacity = nextOpacity;
      if (handleEl) handleEl.style.opacity = nextOpacity;
    });
  });
});
]]></script>
</svg>
"""

with open(svgfilename, "r", encoding="utf-8") as f:
  svg_content = f.read()

svg_content = svg_content.replace("</svg>", js_block)

with open(svgfilename, "w", encoding="utf-8") as f:
  f.write(svg_content)

plt.show()
