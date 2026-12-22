# FeatureScripts

> **The files aren't in this folder yet.** They'll be added once the new case is modelled and test-printed. The table lists the first case's features.

Onshape custom features for the printed parts. Each `.fs` file here is the source of one feature studio; the Onshape document link lets people insert it with *Custom features → Add custom features*.

| Feature | File | Onshape | Notes |
|---|---|---|---|
| North N-series threaded filter boss | `filter_boss.fs` | *(link)* | tested fit |
| Dual-filter plenum | `PAPR_Dual_Filter_Plenum.fs` | *(link)* | TPU radial seal into the fan eye |
| Blower-to-bayonet adapter | `blower_to_bayonet_adapter.fs` | *(link)* | venturi pressure taps |
| Bayonet hose socket | `bayonet_socket.fs` | *(link)* | printed and fit-checked |

Conventions all features follow: essentials at the top of the dialog, the rest in collapsed *Advanced* groups; either/or choices as a switch; every part the feature makes is named; when no bodies are picked to cut, the feature outputs a cutter part instead.

Printing: no supports anywhere. Structural parts in polycarbonate or PLA (not PETG); seals in TPU 95A.
