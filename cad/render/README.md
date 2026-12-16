# Card art renderer

Makes the exploded-view art for the PAPR card on dawsonhorvath.com, in the site's style: white hidden-line art at rest, and on hover a purple fill with pink-to-blue lines plus animated airflow.

**Inputs** (not in the repo; put them in `step/`):

| File | What |
|---|---|
| `step/papr.step` | The enclosure assembly exported from Onshape |
| `step/m12.step` | M12 4 Ah battery |
| `step/mask.step` | Full-face mask (its cartridges and the maker's logo are left out of the render) |

The filters and the hose are modelled in `papr_card.py`.

**Run** (needs `pip install cadquery cairocffi pillow`):

```
mkdir -p frames
python3 papr_card.py 24 $(seq 0 23)     # 24 frames, ~50 s each; split the list across cores
sh export.sh                            # -> out/outline-exploded.webp, colored-sprite.webp, airflow.svg
```

Copy `out/*` to `public/assets/projects/papr/` in portfolio-website.

**What's in `papr_card.py`**
- The camera (`V`), looking at the battery and hose end of the unit.
- The explode sequence (`GROUPS`). Frame 0 is assembled, frame 23 exploded. In order: the hose and mask pull away, the battery slides out, the filters unscrew, the plenum lifts, then the top shell lifts.
- Where the filters, battery, mask and hose attach (`BOSSES`, `SOCKET`, `M12_*`, `MASK_*`, `PORT`).

`airflow.py` traces the air path for the hover overlay as moving arrow fields: in through the filters (orange turning mint as the air is cleaned), through the blower and hose, and into the mask. Reduced motion gets a still field.
