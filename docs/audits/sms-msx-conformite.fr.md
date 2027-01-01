# Master System, Game Gear, SG-1000, MSX — contre-vérification de l'audit

Contre-vérification (27/12/2026) des écarts à impact élevé ou moyen de [sms-msx.fr.md](sms-msx.fr.md), par lecture
du code, de msvdp et smstech (Charles MacDonald), du manuel TI TMS9918A et du document SN76489 (Maxim). Les
corrections sont dans m0boy (deepeel en hérite par `gg.c` et `tms9918.c`), épinglées par `test_gg_runtime.c` et
`test_sg1000_runtime.c`, contrôles vus en échec avant. Les numéros sont ceux de la section 0 de l'audit.

Non vérifié sur films : aucun film SG-1000, Master System, Game Gear ou MSX accompagné de sa ROM n'a été rejoué.
Les bouts en bout m0boy (ports `sms`, `gg`, `sg1000`, `msx`, natifs SG-1000, GG et MSX) passent.

| N° | Écart | Verdict | État |
|---|---|---|---|
| 1 | Modes 224 et 240 lignes, texte invalide | confirmé par lecture | à faire (boucle de trame, rendus, hôtes) |
| 2 | PAL | confirmé | à faire (grand chantier) |
| 3 | Port `$3E` ignoré par `gg.c` | confirmé | coupure des E/S (bit 2) faite (1er janvier 2027). Coupure de la RAM et de la cartouche non faite dans le runtime : le code recompilé y accède sans passer par le bus (deepeel les modélise dans son pont) |
| 4 | Manette 2 SMS absente du runtime | confirmé | corrigé : ports `$DC/$DD`, `gg_buttons2`, deuxième manette du programme PC par la fenêtre commune (les firmwares n'en ont qu'une) |
| 5 | Compteur H vivant au lieu de la valeur latée par TH | confirmé (msvdp) | corrigé (latch aux changements de TH par `$3F`) ; pistolet non émulé. L'audit dit à tort la plage `0..0xAA` juste : msvdp donne un compteur 9 bits qui saute pendant le retour ; plage non changée, origine à mesurer |
| 6 | Stéréo GG non appliquée | confirmé | corrigé dans le mélange mono (que le haut-parleur de la console mélange les deux côtés n'est pas vérifié ici) ; sortie stéréo à faire |
| 7 | Bruit en `±volume` au lieu de `0/+volume` | réfuté comme défaut : la source citée propose elle-même de doubler le bruit pour compenser la sortie réelle | non changé |
| 8 | TMS9918 : sprites transparents et hors écran sans coïncidence ; 5S | confirmé (TI §2.3.2) | corrigé (SG-1000, MSX) ; les modes TMS de `gg_vdp.c` n'ont pas été revus |
| 9 | Rendu TMS en fin de ligne | non revérifié | non changé : temporisation, à valider |
| 10 | Clavier et BIOS MSX partiels | confirmé (deux rangées) | clavier corrigé : matrice de 11 rangées, tampon, CHGET attend et CHSNS le lit (m0boy `042aa052`), clavier du PC branché sur le programme MSX (m0boy `593f8259`, `test_pc_frontend`). Restent les routines BIOS non simulées (BASIC, disque, cassette, imprimante) et le mot de mode du 8255 |
| 11 | RAM MSX, slots, MSX2 | limites de plateforme documentées | non changé |
| 12–20 | Faibles ou faible/moyen | non revérifiés | à faire si utile |
