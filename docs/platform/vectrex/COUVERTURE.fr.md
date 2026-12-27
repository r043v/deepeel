# Vectrex : couverture deepeel

La machine Vectrex est ajoutée à deepeel (`src/mach/vectrex_machine.c`,
`src/mach/vectrex_isa.c`, profil `src/profiles/vectrex.c`) autour du runtime
m0boy `targets/vectrex/runtime` (6809, VIA 6522, AY-3-8912). Le bus cartouche
est linéaire (`m->linear = 1`) : `m0recomp --system vectrex` lit directement la
couverture v1 par `m0boy/deepeel_cov.h` en plus de son ancien format
`# m0boy.vectrex.coverage`.

## Exécution

```sh
timeout -k 30 -s INT 120 build/memscan/deepeel vectrex explore CART.vec \
    --cov CART.cov [--bios SYSTEM.vec] [options communes]
```

- Sans `--bios`, un ROM système minimal de 8 Kio est placé en `$E000-$FFFF` :
  son vecteur reset (+`$FFFE`) pointe sur l'entrée de la cartouche calculée
  après l'en-tête `g GCE` (même règle que l'émetteur m0boy). Le code de la
  cartouche est ainsi exploré sans BIOS propriétaire ; `--bios` accepte un
  fichier de 4 ou 8 Kio (Executive ou ROM complète).
- Le VIA est lu/écrit aux adresses `$D000-$D00F` (miroirs `$D800-$DFFF` non
  exposés dans la table, `find` borne `$D000-$D007`).
- Le processeur s'exécute une instruction à la fois (`m6809_step`) avec
  synchronisation VIA (`via_sync`) ; les observateurs `instruction_sink`
  alimentent `on_step`, la RAM `$C800-$CBFF` sert de RAM de travail, la
  cartouche (`$0000-$7FFF`) est indexée en `rom_index`.
- Limites : `vx_draw` est un puits sans dessin (aucun rendu pour l'instant),
  les observateurs de lecture/écriture ne sont pas encore branchés (la
  couverture de données se limite au flux d'instructions), le VIA/PSG n'est
  pas typé par destination, et `--bios` n'est pas encore exposé dans le
  profil de campagne (pas de chaîne native avec BIOS intégré par défaut).

## Couverture v1

Le noyau générique écrit l'en-tête
`# deepeel vectrex coverage v1 (generic kernel)` et des lignes
`bank offset flags hits run` dont l'index `bank * $4000 + (offset & $3FFF)`
est l'offset de la cartouche (0 à 32767). `m0recomp` lit ces lignes
directement ; sur la fixture synthétique `vxfix.vec` (branche `BEQ` avec un
côté forcé et boucle finale), l'exploration produit une section
`rom-index 14-26`, 11 octets naturels, 2 forcés, 7 octets exécutés au total
et le projet Vectrex généré compile (`vx_gen.c`). Ces nombres sont des
observations de l'outil, pas des mesures matérielles.
