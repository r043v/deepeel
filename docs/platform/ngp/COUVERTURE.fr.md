# Neo Geo Pocket : exploration et couverture

Norme commune : [COUVERTURE](../../COUVERTURE.fr.md).

## Surfaces matérielles (norme §3)

Inventaire des surfaces (11), avec leur contribution :

| Surface | État | Exigé |
|---|---|---|
| TLCS-900H + bus (espace plat 24 bits, banques XWA/XBC/XDE/XHL, XIX/XIY/XIZ/XSP) | plein m0boy ; décodeur réconcilié avec l'interpréteur (`src/cpu/tlcs900/`) ; conditions 0-15 sur SR, DJNZ condition 16 | Obs. |
| WRAM 8 Kio `$4000-$7FFF` + Z80 son partagé | plein m0boy ; `ram_index`/`ram_view` ; exécution WRAM rattachée aux octets sources en ROM | Obs. + Type |
| K2GE / K1GE (mode couleur et mono) | plein m0boy ; fenêtres `$8000-$BFFF` dans le registre (`find` large) | Obs. |
| Palette, sprites, VRAM | plein m0boy ; copies tracées, VRAM typée | Obs. + Copie |
| PSG / DAC, musique | plein m0boy ; canaux typés | Type |
| Timers + IRQ (table de vecteurs en RAM `$6FB8`, 18 entrées) | plein m0boy ; VBLANK/TIMER0 conditionnés par INTCTRL (`irq_alt`), vecteurs semés (G1) | Obs. + Sonde |
| Manette (espace de travail BIOS `$6F82`) | plein ; 9 sondes de valeur, `--pad-full` pour les 256 masques hors défaut | Sonde |
| BIOS synthétisé (installer les vecteurs, amorce cartouche) | plein ; le PC de reset est l'entrée de l'en-tête (`$20001C`) | Obs. |
| Flash cartouche (sauvegardes) | plein m0boy ; fenêtres `$200000/$800000`, commandes `AA`/`55` (effacement secteur 8 Kio, programme `A0`, remise `F0`) ; identifiant/état occupé non modélisés | Obs. |
| RTC | ◐ lue statique `DP_IMPL_EVENT` (sonde de valeur à porter, §3.9) ; horloge figée au 1er janvier 2026, réglages du film non propagés | Sonde |
| Port de communication (SIO) | ✗ absent — limite documentée | — |
