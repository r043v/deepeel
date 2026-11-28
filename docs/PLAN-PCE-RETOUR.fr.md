# Retour du PCE dans le noyau (inventaire du retrait 0.369.0)

Le retrait du moteur PCE historique (dc20e4d4, 0.369.0) a consigné ses écarts de
couverture dans `PLAN-COUVERTURE-MAX.fr.md` (`fix_pce_tam*`, `fix_pce_disp`,
`fix_pce_sibling`, `fix_pce_adpcm`/`fix_pce_sgx`, `fix_pce_slide`, `fix_pce_ind`).
L'inventaire complet de l'ancien `pce/explore.c` (2 130 lignes) contre le noyau a
relevé quatre écarts **non consignés** et plusieurs pertes acceptables. Ce plan
traite les non-consignés d'abord ; les consignés restent au plan général.

## Fait ici (tranches 1)

1. **Fourches pad `$1000` (S2 de l'ancien moteur)** — le mécanisme générique D10
   (`pad_full`, `core.c:3015`) est câblé mais le hook `pce_event_probe`
   (`pce_machine.c`) ne couvre que VDC-status et les unmask IRQ : aucun
   détecteur de lecture manette. Retour : `lda/tst abs $1000-$13FF` sous la
   page `0xFF` (le pont route `(at & 0x1C00) == 0x1000` vers le pad seulement
   là), un bouton par alternative, tous les masques avec `--pad-full`. Le
   détecteur vient de l'ancien `reads_pad()` ; le plafonnement (site, compteur
   saturant) est celui du noyau. `m->input_bits = 0xFF` sur la machine.
2. **Vecteurs (G1)** — le semis par le registre plateforme couvrait déjà
   IRQ2/IRQ1/timer (`pce_entries`, `cell = 1`) ; il manquait le NMI
   (`$FFFC`), ajouté. L'option morte `--seed-vectors` répond « option
   retirée » (l'ébauche d'un `m->vector_seeds` dédié a été abandonnée :
   doublon du mécanisme générique).
3. **CLI honnête (P14/M4 côté `pce`)** — retrait des lignes mortes de
   `cmd_pce` (`--seed-vectors`, `--pad-fork-cap`, `--irq-fork-cap`,
   `--no-static`, `--no-infer`, `--loop-cap`, `--ctx-cap`, `--ctx-live`,
   `--novelty*`, `--bank-dispatch`, `--demo`, `--lot`, `--tree`,
   `--export-state`, `--second-pass`) : réponse explicite « option retirée
   avec le moteur historique ». Alias `--play`/`--sessions` →
   `--play-frames`/`--play-sessions` du noyau (le compteur frame du pont les
   porte déjà). Usage-string aligné sur les options réelles. Le volet commun
   des macros `DP_CLI_*` (NES en profite autant) reste à M4.
4. **VCE : la donnée couleur est typée** — le port de donnée couleur VCE
   (`$0404-$0405` du bus, `pce_data_dest`) retourne `DP_DEST_CRAM`, comme le
   port de donnée VDC retourne déjà `DP_DEST_VRAM` : les palettes entrent dans
   la couverture typée du noyau (canal 3 de l'ancien moteur, sans sa fusion de
   flux — l'essentiel est le typage, pas le journal).

Fixtures : `fix_pce_pad` (lecture pad, deux bras), `fix_pce_vec` (deux
vecteurs distincts), lignes dans `tests/kernel_fixtures.sh`.

## Non consigné, délibérément pas repris

- BBR/BBS inversion de bit, IRQ forks + jitter, sessions aléatoires, jobs 2,
  music-rip, compteurs de coupures : équivalents génériques du noyau (vérifié).
- `pstm` (rejeu de décodeurs), journaux détaillés (interruptions, écritures
  registres), play-pool, loop-cap à paliers : rendement jamais isolé ou
  remplacé par la frontière/pool du noyau.

## Fait ici (tranches 2)

5. **Suivi `lda #page ; tam #bit` (S2, `fix_pce_tam*`)** — `DpIsa.acc_map_write`
   + `DpMachine.map_sel_write`, la simulation de banques de la closure suit la
   continuation sous les fenêtres re-mappées (générique : toute ISA à
   sélecteur écrit par A peut l'utiliser).

## Tranches suivantes (au plan général, pas ici)

| Objet | Où |
|---|---|
| Suivi `lda #page ; tam #bit` + fermeture par fenêtres MPR (`mapchange` dans `DpIsa`, M1) | `fix_pce_tam*` |
| Bank-dispatch statique (runs ≥3 mots à bits de fenêtre) + consommateur JPT1-PCE | `fix_pce_disp` |
| Siblings S5 (voisins des mots copiés vers le VDC) | après les canaux de copie |
| Timeline MPR (journal seq/pc/fenêtre old→new) en sortie | diagnostic |
| Énumération complète des index de table (`--rom-table-limit` du projet de référence, 256 index sans hypothèse d'alignement) | `fix_pce_ind` |

Technique de référence pour l'énumération d'index :
[rages4calm/pcenginerecomp](https://github.com/rages4calm/pcenginerecomp) (MIT),
dont l'analyseur statique opt-in par politiques de faits (ALU/branch/stack,
`docs/STATIC_DISCOVERY.md`) est aussi le modèle le plus propre de couche
statique composable — à comparer avec le solve concolique du noyau.
| Typage CD-ROM2/ADPCM par origine (taint disque) | `fix_pce_adpcm` |
| Go-Explore générique (archive d'états, empreinte écran, octet de vies ; 23,6 % observés sur Raiden contre 17,6 % en jeu aléatoire) | §3 du plan général |

Les nombres produits sur ROMs réelles restent des observations de l'outil.
