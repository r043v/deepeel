# Vectrex : couverture deepeel

La machine Vectrex est ajoutée à deepeel (`src/mach/vectrex_machine.c`,
`src/mach/m6809_isa.c`, profil `src/profiles/vectrex.c`) autour du runtime
m0boy `targets/vectrex/runtime` (6809, VIA 6522, AY-3-8912). Le bus cartouche
est linéaire (`m->linear = 1`) : `m0recomp --system vectrex` lit directement la
couverture v1 par `m0boy/deepeel_cov.h` ; l'hôte `--coverage` écrit cette v1 et
l'ancien format `# m0boy.vectrex.coverage` est refusé.

## Exécution

```sh
timeout -k 30 -s INT 120 build/memscan/deepeel vectrex explore CART.vec \
    --cov CART.cov [--bios SYSTEM.vec] [options communes]
```

- BIOS de 4 ou 8 Kio : `--bios`, sinon le seul fichier « bios » de cette taille à côté de la cartouche.
  Sans BIOS, le vecteur reset pointe sur l'entrée de la cartouche calculée après l'en-tête `g GCE` (même règle
  que l'émetteur m0boy) : le code de la cartouche s'explore sans ROM propriétaire.
- Les lectures et écritures de données du processeur sont vues par `on_read` / `on_write` ; les prélèvements
  d'opcodes ne le sont pas. `regs vectrex` expose les 16 registres du VIA (`$D000-$D00F`).
- Limites : `vx_draw` est un puits sans dessin (aucun rendu), le VIA et le PSG ne sont pas typés par destination.

## Couverture v1

Le noyau générique écrit l'en-tête
`# deepeel vectrex coverage v1 (generic kernel)` et des lignes
`bank offset flags hits run` dont l'index `bank * $4000 + (offset & $3FFF)`
est l'offset de la cartouche (0 à 32767). `m0recomp` lit ces lignes
directement ; sur la fixture synthétique `vxfix.vec` (branche `BEQ` avec un
côté forcé et boucle finale), l'exploration produit une section
`rom-index 14-26`, 11 octets naturels, 2 forcés, 7 octets exécutés au total
et le projet Vectrex généré compile (`vx_gen.c`). Les têtes statiques portent
`kStart` ; `m0recomp` ne suit plus de branches ni de vecteurs par lui-même.
Ces nombres sont des observations de l'outil, pas des mesures matérielles.

## Recompilation : image et son

`cov_loop_vectrex` compare les empreintes d'état, d'image PPM et de son WAV entre la passe
interprétée et la passe traduite de la fixture synthétique ; `tests/test_vectrex_e2e.py`
compare aussi l'image et le WAV à `--interp` sur la cartouche de dessin et le code aléatoire.
