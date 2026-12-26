# GBA : comparaison et synchronisation

## Fenêtre comparative Game Boy Advance (2026-12-24)

`desync run --platform gba --rom ROM --movie FILM.vbm --movie-id 2139M --watch --reference-producer CMD` montre m0boy à côté de la
référence, trame pour trame. `CMD` écrit un flux DRP1 avec le bloc `@screen` dans `$DEEPEEL_REF_PIPE` ; elle reçoit aussi
`$DEEPEEL_REF_ROM`, `$DEEPEEL_REF_MASKS` (u16 par trame, ordre de KEYINPUT, 1 = appuyé) et `$DEEPEEL_REF_FRAMES`. Avec mGBA :

    mgba_dsy libmgba.so "$DEEPEEL_REF_ROM" BIOS "$DEEPEEL_REF_MASKS" "$DEEPEEL_REF_PIPE" 0 $((DEEPEEL_REF_FRAMES-1)) --skip-bios

`DEEPEEL_REF_NAME` nomme la référence. `GBA_EEPROM_CYCLES=108368` garde la durée réelle de l'EEPROM contre mGBA (le profil VBA la met
à zéro). `SDL_AUDIODRIVER=dummy` coupe le son.

Un film BizHawk (`.bk2`) joue l'intro du BIOS : donner `--bios gba_bios.bin` et retirer `--skip-bios` de la référence. Il faut aussi la
bibliothèque mGBA de la version du film (dans le dépôt BizHawk, `git show 2.9.1:Assets/dll/libmgba.dll.so`) : une plus récente fait
dérailler le 6214M (Minish Cap). Le profil `BizHawk 2` règle la prélecture créditée (`GBA_MGBA_PREFETCH=1`) et l'EEPROM à 115 000 cycles.
