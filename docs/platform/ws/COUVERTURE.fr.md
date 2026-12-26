# WonderSwan : exploration et couverture

Norme commune : [COUVERTURE](../../COUVERTURE.fr.md).

## Surfaces matérielles (norme §3)

Le pont m0boy (`targets/wonderswan/runtime`, V30MZ + SoC), plateforme
« ws » complète sur le noyau générique, modèle NGP (§7.4) :

- bus linéaire 20 bits (segment << 4 | offset) : RAM 64 Kio `$00000-$0FFFF`,
  SRAM `$10000-$1FFFF`, ROM `$20000+` par segments de 64 Kio (registres
  `$C0-$C3`, mappers 2003 `$CC-$D5`) ;
- registre des ports IN/OUT `$00-$D5` (34 entrées, `deepeel regs ws`) ;
- IRQ : registre de base `$B0` + 8 sources (ligne, timers h/v, vblank,
  série), vecteurs lus en segment 0 (`vector_seeds`, convention large MD),
  fourches IRQ par patch `irq_pending` (`irq_alt`) quand la source est
  démasquée et IF posé ;
- décodeur statique V30MZ (`src/cpu/v30mz/`) : longueur/flux/conditions
  (70-7F, loop/jcxz en conditions CX), opérandes absolues (moffs, modrm
  mod 0 rm 6), désassemblage ; couverture d'opcodes calée sur le runtime
  m0boy (les formes qu'il refuse sont illégales) ;
- sondes : manette (ports `$B5/$B6`, secousse sèche puis pad tenu, 9
  alternatives par défaut, `--pad-full` pour les sous-ensembles), IRQ ;
- repères d'observation par les sinks du runtime (instruction, lecture,
  écriture, ports) — les fetchs d'opcode sont exclus de la lecture de
  données (`ws_peek`) ;
- replay TAS : BizHawk `.bk2` plateforme `WS` (X1 gauche, X3 droite, Y1
  haut, Y3 bas, A/B/Start), timing BizHawk du runtime (verrouillé
  clock-par-clock contre Cygne, dérive permanente nulle sur le TAS
  Rockman & Forte 79796 trames) ;
- boot : style watch TAS (start IO Cygne, SRAM pile adossée).

Surfaces restantes : RTC modélisée mais sans sonde de valeur ; port série
observé sans pair ; EEPROM cartouche observée/typée.
