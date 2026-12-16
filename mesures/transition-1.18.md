# Mesures — transition immobile → mouvement (1.18), 2026-12-16

Machine : Windows 11, RTX 4060 Ti 8 Go, écran 144 Hz, jeu en 2560×1440
(rendu interne 1488×832, upscale). Vidéo : capture 1920×1080 à 30 fps
(quantification ±33 ms), analyse image par image (différences moyennes +
tracking par corrélation de phase sur la carte et les pins séparément).

## Chiffres relevés dans la vidéo (stats affichées à l'écran)

- Jeu dans l'écran carte : **~27 fps** (36,9 ms/frame en moyenne)
- **1 % low : 10 fps (95,5 ms)** ; 0,1 % low : 9 fps (113 ms)
- Plus longue frame : **114 ms**

## Transition mesurée (après 4,37 s d'immobilité, t = 105,17 s de la vidéo)

- Images 1–35 : parfaitement immobiles.
- Image 36 : pins (−2, 0) px, carte (−1, +1) px.
- Image 37 : pins (−10, +4) px, carte (0, 0) px.
- Image 38 : carte (−19, +7) px, pins (−20, +8) px.
- Décalage cumulé pins/carte pendant le pan : ≈ −13 px en x, +4 px en y ;
  les incréments par image concordent ensuite à ~1 px près.
- Images sans déplacement pendant le mouvement : ~21 % des images capturées
  (37, 39, 44, 52, 55, 60, 65, 69, 74, 80 sur la fenêtre analysée),
  compensées par des sauts de 45 à 94 px/image.
- Déplacement total sur la fenêtre de 4 s : carte (−622, −417) px,
  pins (−598, −422) px.

## Fenêtre « saccades ~30 fps puis 144 fps fluide » (~0,5–0,75 s)

Au démarrage d'un déplacement, le jeu streame la nouvelle zone : frames
longues répétées (95–114 ms relevés ci-dessus). Le chemin d'ancre de
`CameraSyncBuffer::push` se déclenche pour tout écart > 65 ms : chaque
frame longue se termine par le même schéma (échantillon retardé figé
pendant le syncDelay, puis déplacement d'une frame de jeu traversé en
4 ms). Simulation fidèle au code (poll 4 ms, frame jeu 40 ms, délai
40 ms, caméra 100 px/s) : ancre actuelle → premier mouvement à +40 ms,
pic de vitesse affichée **550 px/s (×5,5) pendant ~8 ms** ; ancre étalée
sur la frame estimée → premier mouvement à +8 ms, pic **114 px/s (×1,1)**.
Quand les frames du jeu redeviennent régulières (~37 ms), l'interpolation
redevient continue et l'overlay présenté à 144 Hz paraît fluide.

## Pics carte immobile (refresh du gate)

CSV joints (`perf-pins-*.csv`, 1 ligne/s, protocole : zoom arrière dense,
mouvement continu 30–60 s par build) : en 1.18 sans sprites, passe pins
à ~1 004 icônes dessinées = **6,59 ms** (max 9,54 ms) ; le refresh de
sécurité du gate (0,5 s) redessine cette passe **2×/s** pour une image
identique. Avec sprites : 1,15 ms par passe à densité comparable.
Détail complet dans `resultats-2026-12-16.md`.
