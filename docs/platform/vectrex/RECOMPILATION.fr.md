# Vectrex : exploration et recompilation

État relevé le 27 décembre 2026. Méthode, limites des mesures et chantiers communs :
[audit des recompilateurs](../../RECOMPILATION-AUDIT.fr.md). Les gains sont des estimations.

- Manque pour le [modèle fidèle](../../RECOMPILATION-MODELE-SATURN.fr.md) : retour (P3).
- [Vrai portage](../../RECOMPILATION-PORTAGE.fr.md), difficulté propre : très forte : l'image dépend du temps des écritures VIA ; rester fidèle.

## Exploration dans deepeel

`deepeel vectrex explore CART.vec [--bios BIOS.vec] --cov CART.cov` ajoute la machine Vectrex
(6809 + 6522 VIA + AY-3-8912) au noyau commun. Le BIOS de 4 ou 8 Kio est facultatif (pris aussi à côté de la cartouche ;
sans lui, voir [couverture](COUVERTURE.fr.md)). `regs vectrex` expose le registre de 16 entrées VIA (dont les
minuteries et l'IRQ VIA) ; les lectures et écritures de données du CPU sont vues par les
observateurs du noyau (`on_read`/`on_write`), les prélèvements d'opcodes ne le sont pas. Le
registre de périphériques est celui du profil, les régions sont la cartouche `0000-7fff`,
la RAM `c800-cbff`, la VIA `d000-d00f` et la ROM système `e000-ffff`.

La couverture sort au format commun :

```text
# deepeel vectrex coverage v1 (generic kernel): bank offset flags(...) hits
00 000e 21 1
...
```

Les têtes de la cartouche sont indexées par leur décalage dans le fichier ; celles du BIOS
gardent leur adresse CPU `e000-ffff`. Un projet recompilé avec `M0_COVERAGE=FICHIER` signale
en v1 les têtes qu'il a dû interpréter, avec leur `# rom` ; `m0recomp --coverage` relit ce
fichier (format v1 seulement ; l'ancien profil texte sans `kStart` est refusé).

## Mesure (instructions hôte par instruction invitée)

Relevé du 27 décembre 2026 avec le code courant sur fixture synthétique (aucun jeu),
`perf stat -e instructions:u`, via `memscan/tests/bench_platforms.py`. La cartouche synthétique
attend l'IFR par la minuterie T2 puis exécute une boucle de 10 instructions avec lecture et
écriture RAM et `JSR`/`RTS` ; deux charges K=32 et K=160, 20 trames, le coût fixe de trame et
l'attente VIA s'annulent par différence. Les instructions invitées sont comptées par le delta
de la boucle (K2−K1)×10×20 trames.

| Plateforme | Code traduit | Interpréteur du même projet | Méthode |
|---|---:|---:|---|
| Vectrex (6809) | 18,00 | 143,38 | différence entre les charges K=32/160, 20 trames, attente VIA sautée |

L'ancien relevé (11,1/145,1 sur une boucle de 11 instructions/47 cycles en 600 trames) venait
d'une autre fixture et d'un autre décompte ; il est remplacé par le chiffre ci-dessus. Le
projet traduit compile les régions 6809 (`src/vx_gen.c`), la boucle d'attente VIA étant sautée
par le détecteur de spin ; le même binaire avec `--interp` sert d'oracle. Le test
`tests/test_vectrex_e2e.py` compare la ligne d'état (`run_hash`, registres, hash RAM), l'image
PPM et le son WAV à l'interpréteur, sur le programme de dessin et les huit graines aléatoires
(la fixture écrit aussi l'AY-3-8912 pour un son non silencieux) ; il ne teste pas la boucle de
retour des manques. `cov_loop_vectrex` compare en plus `image_hash` et `audio_hash` entre les
passes interprétée et traduite.
