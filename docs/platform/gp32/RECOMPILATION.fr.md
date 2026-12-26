# GP32 et GBA : recompilation ARM

Constats du 26 décembre 2026 (m0boy `018d3be`, deepeel `465077c`), issus de l'[audit des recompilateurs](../../RECOMPILATION-AUDIT.fr.md).
Les gains sont des estimations. Détail du cœur et des mesures : [ARMv4T.fr.md](ARMv4T.fr.md).

### A1. ARM : deux traducteurs « un pas par instruction » alors que le traducteur par blocs existe ailleurs

- Où : `recompiler/src/system/gba_aot.cpp:171` (`BEGIN` par instruction), `targets/gba/runtime/gba_aot_code.h:83` à `:97`
  (`gba_begin`, `gba_fetch_at`, `gba_advance`), `recompiler/src/system/gp32_aot_templates.inc:264` et `:274`
  (`FETCH`, `EXECUTE`) ; en face, memscan `src/mach/gba_native_emit.cpp:423` (`block_text`).
- Coût : 60,29 et 35,29 par instruction (mesurés, tout compris). Chaque instruction paie attention ou interruption,
  lecture du mot, temps de bus, écriture de r15, compteur et budget.
- Faire : porter le traducteur par blocs de memscan dans m0boy (`cpu/armv4t/`), l'utiliser pour la GBA, la GP32 et
  l'exploration de deepeel. Un contrôle « le bloc n'atteint pas l'échéance » à l'entrée, registres et drapeaux en
  locales, temps ajouté à la fin, pas précis en repli. La GP32 ajoute la ligne de cache et la MMU à la garde d'entrée.
- Gain estimé : GBA 60 vers 35 à 45, GP32 35 vers 22 à 28, avec A2.
- Risque : moyen à élevé (dates des IRQ et des DMA, prélecture GBA, fautes GP32). Effort : G.
- Vérifier : `tests/gba_native.py`, parités de registres deepeel, trace de 300 trames, 850 VBlank GP32, état et pixels
  identiques ; `perf stat -e instructions:u`.

### A2. ARM : le traducteur par blocs laisse de côté une grande partie du code

- Où, memscan `src/mach/gba_native_emit.cpp` :
  - `:542` : en ROM, un bloc s'arrête au premier accès mémoire et à toute instruction à cycles internes. Les blocs de
    cartouche, où vit l'essentiel du code, ne contiennent donc que de l'ALU ;
  - `:103` : en ARM, toute instruction conditionnelle arrête le bloc ;
  - `:90` : les accès Thumb à déplacement par registre ne sont pas pris ;
  - `decode` (`:44`) : ni branchements, ni `LDM`/`STM`/`PUSH`/`POP`.
- Coût : chaque rupture repasse par le noyau et `dp_enter` ; part dynamique **non mesurée**.
- Faire : d'abord compter les causes de rupture, pondérées par les exécutions. Puis, dans cet ordre probable :
  branchement direct en fin de bloc et enchaînement bloc à bloc ; conditionnelles ARM (le code `f.cond` existe déjà en
  aval) ; déplacement par registre ; accès en ROM avec l'état de prélecture calculé dans le bloc (cycles constants quand
  `WAITCNT` est inchangé, sinon repli) ; transferts multiples en RAM.
- Gain estimé : 10 à 20 instructions hôte par instruction sur la GBA, recouvre A1.
- Risque : moyen (prélecture et open bus). Effort : M par famille.
- Vérifier : comme A1, plus un test différentiel par famille (`tests/gba_native_check.c`).

### A3. ARM : drapeaux et CPSR coûteux dans le chemin courant

- Où : `targets/common/runtime/armv4t_alu.h:70` à `:100` (somme en 64 bits, NZCV reconstruit dans la position du CPSR),
  `:14` (`armv4t_pass` recalcule n, z, c, v), `targets/gp32/runtime/arm920t_aot.inc:40` (`gp32_alu` lit et réécrit le CPSR).
- Coût : estimé à 6 à 12 instructions x86 par instruction à drapeaux ; à confirmer par `objdump`.
- Faire : dans les blocs, garder N et Z comme dernier résultat, C et V séparés, et ne recomposer le CPSR qu'aux sorties
  (ce que fait déjà l'émetteur NES). Utiliser `__builtin_add_overflow` / `__builtin_sadd_overflow`. Tester la condition
  directement sur ces locales.
- Gain estimé : 2 à 5 instructions hôte par instruction. Risque : faible. Effort : M.
- Vérifier : `test_armv4t_alu.c`, `tests/test_arm_isa.c`, `objdump` d'un bloc témoin.

### A4. ARM : aucune boucle d'attente reconnue

- Où : `gba_aot.cpp`, `gp32_aot.cpp`, `gba_native_emit.cpp` (aucune détection ; la GBA ne saute que `HALT`, la GP32
  regroupe les horloges des périphériques sans sauter les lectures du programme).
- Coût : non mesuré ; dépend du jeu. Les runtimes 8 et 16 bits ont tous cette détection.
- Faire : la passe commune (voir « Infrastructure ») sur le bloc « lire une adresse, tester, reboucler » : avancer
  jusqu'à la prochaine échéance du bus. Puis les attentes à compteur.
- Gain estimé : nul à très fort selon le jeu, sur le total par trame et non sur le ratio.
- Risque : moyen (registres qui changent sans échéance, prélecture). Effort : M.
- Vérifier : sortie de boucle au même cycle, état identique sur rejeu.
