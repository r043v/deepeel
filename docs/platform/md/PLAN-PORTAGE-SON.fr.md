# Plan : synthèse native de l'YM2612 et du PSG

Contexte permanent de ce chantier. Le relire au début de chaque session, l'actualiser à la fin (état, mesures,
prochaine action vérifiable). Modèle général : [RECOMPILATION-PORTAGE.fr.md](../../RECOMPILATION-PORTAGE.fr.md).

## Règles de travail

- Dépôts `deepeel` (`memscan`, branche `master`) et `m0boy` (branche `main`), **à jour** (`git pull --rebase` avant
  chaque étape et avant chaque push). Pas de branche ni de copie gardée à part.
- Une étape par session : implémenter, test ciblé, commit, push, mise à jour de ce plan et de
  [`JOURNAL.fr.md`](JOURNAL.fr.md), puis pause. La suite de tests complète se passe à la fin du plan.
- Signature : `Co-Authored-By: GLM <noreply@z.ai>` ; auteur git inchangé.
- Aucune ROM, aucun son, aucun journal d'écritures d'un jeu dans les dépôts.
- Aucun code repris d'un autre émulateur. ymfm reste un oracle de test, jamais lié à un projet généré.
- Toute divergence se traque avec `deepeel desync` ; un reverse fait à la main doit ensuite l'enrichir, sans cas propre
  à un jeu.
- Sans son réel (`SDL_AUDIODRIVER=dummy`), gros fichiers sur `/run/media/m/Windows`, au plus 2 compilations en parallèle.
- **Hors de ce plan : le 68000 et le Z80** (autre agent). Ici, seulement ce qui reçoit les écritures de registres et
  produit les échantillons.

## Point de départ (30 décembre 2026)

- `targets/megadrive/runtime/md_ym2612.c` : un échantillon à la fois (`md_ym_sample`), toutes les 144 horloges.
- `md_full_audio.c` : PSG, mélange, rééchantillonnage à 44,1 kHz, retrait du continu ; `audio_run` rattrape l'instant
  de chaque accès. L'état (busy, minuteries) est lu par le 68000 et le Z80.
- Le même cœur sert l'OPNB de la Neo Geo (`md_ym_sample_opnb`). Les SG, SMS et Game Gear ont leur propre PSG
  (`sg_audio.c`).
- Oracles : test `megadrive_ym2612_matches_ymfm`, `--ym-log` (écritures YM datées à l'échantillon), `--wav`,
  `audio_hash`.
- Part du son : dominante d'après `../m0boy/docs/M68K.fr.md` (le 68000 ne pèse que 2 à 3,5 %). **Répartition entre
  YM2612, PSG, mélange et Z80 non mesurée** : étape 0.

## Cible

Une bibliothèque de puces, sans notion de cycle du processeur :

```c
chip_write(chip, date, banque, registre, valeur);  /* date en échantillons */
chip_status(chip, date);                           /* minuteries et busy, calculés, sans synthèse */
chip_render(chip, n, sortie);                      /* un bloc : écritures datées appliquées à leur échantillon */
```

**Critère unique de justesse** : à journal d'écritures égal, les échantillons sont **identiques à l'octet** à ceux du
cœur actuel. Le natif change la façon de calculer, pas le résultat. Aucune tolérance n'est nécessaire.

## Étapes

### 0. Instruments et mesure
- `--ym-log` reçoit aussi les écritures du PSG ; un rejoueur relit un journal et produit le PCM sans la machine.
- Comparer par `desync` le rejeu à l'ancien cœur et au nouveau ; étendre l'outil s'il ne sait pas le faire.
- Mesurer (`perf`) sur trois jeux au moins, en portage : YM2612, PSG, mélange, Z80, reste.
- **Fini quand** : le tableau est consigné et le rejeu d'un journal reproduit `audio_hash`.

### 1. Interface de bibliothèque
- Sortir la synthèse de `MdFull` : état des puces, file d'écritures datées, rendu par bloc (d'abord en appelant le cœur
  actuel échantillon par échantillon).
- **Fini quand** : la Mega Drive et la Neo Geo passent par cette interface, `audio_hash` inchangés.

### 2. État sans synthèse
- Minuteries A et B, drapeaux, busy : calculés à partir des dates. Une lecture d'état ne force plus de rendu.
- Le CSM (la minuterie A déclenche des touches) devient un évènement daté de la file.
- **Fini quand** : essais différentiels aléatoires d'écritures et de lectures, identiques à l'ancien cœur.

### 3. YM2612 par blocs
- Entre deux évènements : canal par canal sur tout le bloc, registres en locales, opérateurs silencieux réduits à leur
  enveloppe, une boucle spécialisée par algorithme.
- Couvrir LFO, SSG-EG, canal 3 spécial, rétroaction, DAC, panoramique, défaut du DAC 9 bits.
- **Fini quand** : identique à l'octet sur journaux aléatoires et réels, `megadrive_ym2612_matches_ymfm` réussi, coût
  mesuré.

### 4. PSG par blocs
- Calculer les fronts au lieu de compter à 223,7 kHz ; bruit à registre 16 bits (variante Sega) conservé.
- Mutualiser avec le PSG des SG, SMS et Game Gear, variantes en paramètre.
- **Fini quand** : identique à l'octet sur Mega Drive et Sega 8 bits.

### 5. Mélange et sortie par blocs
- Mélange, rééchantillonnage 44,1 kHz et retrait du continu sur le bloc entier.
- Cibles sans division matérielle (AKA, META) : aucune division dans les boucles.
- **Fini quand** : `audio_hash` inchangés, coût mesuré.

### 6. Portage
- En `--md-port`, les écritures s'accumulent et un bloc est rendu par trame ; plus de rattrapage à chaque accès.
- Les échantillons DAC gardent leur date : leur cadence vient de celle des écritures.
- **Fini quand** : mêmes `audio_hash` qu'avant l'étape, gain mesuré, films rejoués sans adaptation.

### 7. Vitesse
- SIMD sur x86 si la mesure est gagnante (la version scalaire reste pour l'AKA) ; rendu sur le second cœur de l'AKA.
- **Fini quand** : chaque variante est mesurée et identique à l'octet ; les perdantes sont retirées.

## Cas à ne pas oublier
- Instantanés : la file d'écritures en attente fait partie de l'état.
- PAL et NTSC (887 échantillons par image en PAL).
- Puce discrète contre ASIC : le comportement actuel est la référence, ne rien « corriger » ici.

## État

| Étape | État |
|---|---|
| 0. instruments et mesure | à faire |
| 1. interface | à faire |
| 2. état sans synthèse | à faire |
| 3. YM2612 par blocs | à faire |
| 4. PSG par blocs | à faire |
| 5. mélange | à faire |
| 6. portage | à faire |
| 7. vitesse | à faire |

Prochaine action : étape 0, ajouter les écritures PSG à `--ym-log` puis écrire le rejoueur.
