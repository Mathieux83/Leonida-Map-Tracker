# Mesures opti-2 (sprites) — 16/12/2026

Protocole : builds de mesure `perf/measure-118-baseline` (main 1.18 + instrumentation) et
`perf/measure-118-sprites` (sprites + même instrumentation), CSV 1 ligne/s
(`perf-pins.csv`), carte native ouverte, zoom arrière dense, mouvement continu
(déplacements + zooms). Machine de Mathieux (RTX 4060 Ti, écran 144 Hz).
Lignes « mouvement » = `drawn_per_frame > 300`. CSV bruts :
`perf-pins-baseline-2026-12-16.csv` (67 lignes), `perf-pins-complet-2026-12-16.csv`
(99 lignes sprites).

## Résultats (moyennes pondérées par frames, lignes mouvement)

| | Baseline 1.18 | Sprites | Δ |
|---|---|---|---|
| Pins dessinés/frame (moy.) | 581 | 685 | runs comparables par tranche ci-dessous |
| Dessin (draw_ms) | 3,659 ms | 0,707 ms | **−81 %** |
| Passe pins totale | 3,804 ms | 0,885 ms | **−77 %** |
| Coût par icône | 6,30 µs | 1,03 µs | **−84 %** |
| Appels D2D/icône | 3,06 | 1,00 | 3–6 appels → 1 DrawBitmap |
| Scan/projection | 0,146 ms | 0,179 ms | inchangé (grille PR #4) |
| Construction des sprites | — | 0,006 ms/frame | négligeable (max 0,095 sur 1 s) |
| Fallbacks dessin direct | — | 0,4/frame | cache chaud quasi total |

Par tranche de densité (comparaison à charge égale) :

| Tranche | Baseline draw | Sprites draw | Baseline pins | Sprites pins |
|---|---|---|---|---|
| 300–600 pins | 2,690 ms (424 pins) | 0,519 ms (487) | 2,803 | 0,671 |
| 600–900 pins | 4,588 ms (734) | 0,742 ms (715) | 4,760 | 0,924 |
| 900+ pins | 6,343 ms (1 004) | 0,936 ms (943) | 6,594 | 1,151 |

Le coût par icône est stable dans toutes les tranches (6,25–6,34 µs baseline ;
0,99–1,07 µs sprites) : le gain est proportionnel au nombre d'icônes.
Extrapolé aux ~1 400 icônes du mainteneur : dessin ~8,8 ms → ~1,4 ms sur cette machine.

## Pics et pacing

- `pins_ms_max` : baseline 5,5–9,5 ms sur la plupart des secondes en mouvement ;
  sprites majoritairement 1,5–4,4 ms, avec une queue (un pic isolé à 9,35 ms).
  Les pics sont réduits mais pas éliminés ; la construction des sprites n'en est
  pas la cause (≤ 0,095 ms/s).
- La désynchronisation icônes/carte en mouvement est présente **en baseline**
  (confirmé par Mathieux) : la passe pins baseline (3,8 ms moy., pics 9,5 ms)
  dépasse le budget frame 144 Hz (6,9 ms) avec le reste du rendu → presents
  manqués, pins en retard d'une frame sur la carte du jeu. Les sprites ramènent
  la passe à 0,9 ms, mais le pacing overlay↔jeu et le refresh de sécurité du
  gate (2 redraws/s à l'arrêt, pics visibles au framegraph à zoom dense :
  ~6,6 ms × 2/s à 1 000 pins) relèvent du mainteneur — pistes parkées à lui
  remonter séparément.
- fps overlay en mouvement : 130,6 (baseline) vs 122,2 (sprites) — variation
  de run (rythme vsync/jeu dominant une fois la passe pins sous 1 ms), pas un
  effet des sprites.

## Tests

- Suite `leonida_native_verify` complète verte sur la machine de Mathieux,
  dont le nouveau test de comparaison pixel sprite vs dessin direct
  (écart moyen 0,06/255).
- Test visuel en jeu : pins nets aux zooms extrêmes, badges collectés et
  hover/pinned inchangés ; la désynchro en mouvement préexiste en baseline.
