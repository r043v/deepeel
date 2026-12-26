# PC Engine (HuCard et CD-ROM²) : exploration et couverture

deepeel explore les HuCards PC Engine / TurboGrafx-16 avec le cœur de
m0boy : le HuC6280 (`targets/pce/runtime/huc6280.c`), le VDC et le PSG sont
compilés tels quels. Le pont `src/mach/pcemach.c` inclut `pce.c` de
m0boy et intercepte tout le bus hors WRAM : les fenêtres ROM directes du CPU
sont coupées et le pont projette lui-même les pages MPR, ce qui lui permet de
signaler chaque lecture de la cartouche.

## Exploration CD-ROM² et Super CD-ROM²

```bash
mkdir -p output/ys3
python3 tools/pce_cd_image.py "/chemin/Ys III - Wanderers from Ys (USA).zip" output/ys3/ys3.pcecd
build/deepeel pce explore output/ys3/ys3.pcecd --jobs 2 --max-total 1000000 \
    --play-sessions 4 --play-frames 600 --summary output/ys3/coverage.json
```

Le convertisseur accepte les ZIP avec CUE et BIN, les CUE autonomes et les CHD
via `chdman extractcd --splitbin`. Il extrait la première piste MODE1 à partir
d’INDEX 01 et conserve le numéro de piste et, pour les secteurs bruts, son LBA.
Les index du rapport sont les offsets des secteurs utiles de 2 048 octets dans
le `.pcecd`, avant les métadonnées de fin de fichier.

Le pont HuC6280 charge l’IPL et modèle la System Card à haut niveau. Il
sauvegarde les 256 Kio de RAM CD et Super CD, les fenêtres MPR et la provenance
des transferts, ainsi que l’état SCSI, ADPCM et BRAM. Il attribue au disque les
octets exécutés et lus dans les overlays en RAM CD tant que leur contenu
correspond à leur source. Les lectures BIOS et SCSI alimentent l’observateur de
copies. Les bifurcations de pad incluent les appels à `EX_JOYSNS`. Le noyau
réutilise les sessions de jeu et les fourches d’IRQ. La fermeture statique
HuCard et l’inférence de remplissage sont désactivées sur CD, où une même
adresse peut désigner plusieurs overlays et où la piste mélange code et
ressources.

Le modèle couvre notamment le chargement d’overlays et les transferts vers la
VRAM, les commandes SCSI TEST UNIT READY, REQUEST SENSE, READ(6) et les
commandes NEC de lecture audio, de pause, de sous-canal Q et de table des
pistes, une partie des appels vidéo et des vecteurs BIOS, la RAM et les états de lecture ADPCM.
La System Card HLE fournit les opérations de fichiers BRAM, la table des
pistes, le sous-canal Q synthétique et la lecture CDDA avec le fichier audio
optionnel. Le décodeur ADPCM lit le tampon de 64 Kio ou les secteurs du
disque avec `AD_CPLAY`. La lecture continue HLE signale chaque secteur
atteint à l’observateur. Le DMA matériel ADPCM avance à raison de 75 secteurs
par seconde et expose son état au registre $180C. Les registres $1805/$1806
donnent le niveau PCM du canal sélectionné, avec alternance à la lecture de
$1803. Les sous-canaux bruts et les délais mécaniques du lecteur restent à
modéliser.

`--arcade-card` ajoute les 2 Mio partagés, les quatre ports et leurs miroirs
MPR $40–$43, l’auto-incrément, les opérations de décalage et de rotation.
L’exploration enregistre les accès aux ports, y compris via les banques, et
restaure la RAM d’extension avec chaque état de fourche. Les transferts
`CD_READ` vers ces ports signalent leurs octets source au rapport.
Les appels BIOS inconnus sont signalés et arrêtent le chemin concerné. La
provenance peut être perdue lors de copies indirectes ou de recouvrements
partiels successifs dans un même secteur de RAM.

Le CHD et le ZIP de Ys III (USA) fournissent un `.pcecd` identique. Lors
d’une campagne bornée sans TAS, la reprise a rechargé 1 880 états et parcouru
5 218 trames supplémentaires. La couverture cumulée a atteint 7 409 octets
de code naturel, 3 608 de code forcé et 358 400 octets source
distincts marqués par les observateurs de copies. Ce sont des observations
du modèle. Les plafonds de pas et de fourches ont été atteints.

Un rejeu de 9 300 trames à partir d’une session m0boy a observé
661 507 octets distincts, soit 1,306 % des 50 642 944 octets utiles de la
piste de données. Les 20 406 octets exécutés recoupent les plages chargées
par le jeu. Une campagne autonome bornée à cinq millions de pas de
fourche a classé 0,709 % de cette même piste. Ces deux parcours mesurent
des observations différentes et le calcul exclut les pistes audio.

### Journal et profil HLE

```bash
build/deepeel pce explore output/ys3/ys3.pcecd --cd-hle-trace --cd-hle-coverage \
    --jobs 2 --play-sessions 6 --play-frames 900 --max-total 5000000 \
    --summary output/ys3/hle.json 2>output/ys3/hle.log
```

`--cd-hle-trace` écrit sur stderr les appels System Card, leurs arguments,
leur résultat et les copies démarrées par ces appels. Il journalise aussi les
commandes SCSI et les passages par les relais d’IRQ. L’attente de synchronisation
est journalisée à son entrée et à sa sortie. La trace peut être volumineuse
lorsque le noyau rejoue des chemins depuis plusieurs états.

Le BIOS Super System Card 3.0 étudié route `PSG_BIOS` de $E0D8 vers $FE0C.
L’entrée lit le numéro de commande dans `DH` et mappe la banque $02 dans MPR6.
Le HLE configure le timer, enregistre les banques et les tables du pilote PSG,
puis conserve ces paramètres dans les états. Avec `--cd-hle-coverage`, il
court-circuite les commandes de lecture, d’arrêt et de volume implémentées
dans ce profil. Les interrogations renvoient des pistes à l’arrêt. Les
lectures des tables d’index et des entrées de canaux passent par l’observateur
ROM. Le journal indique ces raccourcis avec `result=shortcut`. Les
sauvegardes d’exploration du profil ont une identité propre.

Références [manuel BIOS Hudson](https://github.com/MiSTer-devel/TurboGrafx16_MiSTer/blob/master/docs/Hu7%20CD%20System%20-%20BIOS%20Manual.pdf)
et [manuel du pilote PSG Hudson](https://github.com/MiSTer-devel/TurboGrafx16_MiSTer/blob/master/docs/Hu7%20CD%20System%20-%20PSG%20Driver.pdf).

## Utilisation

    deepeel pce explore jeu.pce [--entry ADDR]... [--seed-banks] [--music-index [FILE]]
        [--multitap] [--arcade-card] [--cd-hle-trace] [--cd-hle-coverage] [options du noyau]

Options du noyau : voir [NES](../nes/COUVERTURE.fr.md#usage). L'en-tête copieur de 512 octets est retiré. Les images de
384 Kio suivent le découpage matériel (256 Kio en `$00-$3F`, la fin en `$40-$7F`) ; les autres tailles sont projetées
modulo leur nombre de pages. Les index ROM sont les offsets physiques.

`--tas` accepte un film BizHawk BK2, ou un texte d'un octet hexadécimal par trame (préfixe `R` pour un reset).

## Ce qui est consigné

- Les deux issues de chaque conditionnel (pour BBR/BBS, le bit en page zéro est inversé), les fourches de manette sur
  les lectures de `$1000` et les fourches d'IRQ (vblank VDC, timer).
- Les copies ROM vers VDC sur quatre canaux : port de données (registre 2), transfert de bloc vers ce port, stockage CPU
  vers la couleur VCE, transfert de bloc vers la palette. Elles sont regroupées en flux, avec un trou d'au plus 8 octets.
- Le balayage statique suit le motif `lda #page ; tam #bit`.

## Graines musicales

`--music-index [FICHIER]` (défaut `output/music_index/music_index.bin`, hors dépôt) cherche la ROM par CRC32 dans
l'index des rips. Un rip HES vérifié octet à octet contre le dump (`src/core/rip_verify.c`) amorce le noyau avec ses
points d'entrée `init` et `play` ; les deux pages MPR du bloc sont vues en `$4000-$7FFF`. Un bloc qu'aucune fenêtre ne montre est refusé et compté.

## Observations sur Raiden (USA)

Ces chiffres sont des observations de l'outil (machine concrète, RAM à
zéro), pas des mesures du matériel.

| passe                                | observé | classé |
|--------------------------------------|--------:|-------:|
| fourches seules, 20 M pas            |  8,7 %  | 20,9 % |
| jeu aléatoire, 13 309 trames         | 17,6 %  | 31,8 % |
| nouveauté, 6 G pas (≈ 3 min)         | 23,6 %  | 39,5 % |

Il s'agit des passes du moteur d'alors (avant le noyau). Aucun film de Raiden n'existe sur TASVideos.

## Correctif m0boy

ST0/ST1/ST2 écrivent toujours sur le VDC (`$1FE000-$1FE003` physique), quelle que soit la projection de MPR0.

Synchronisation des films : [SYNC.fr.md](SYNC.fr.md). Recompilation : [RECOMPILATION.fr.md](RECOMPILATION.fr.md).

## Surfaces matérielles (norme §3)

| Surface | État | Exigé |
|---|---|---|
| HuC6280, VDC, PSG, MPR, timer, IRQ VDC, pad `$1000` | ✅ | — |
| VCE (palette) | copies ROM→VCE typées palette (0.56) ; classe PNG à venir | **Type** palette |
| ADPCM, CD-ROM², System Card | absents ; limites déclarées dans le rapport (0.157) | limites ou libretro |
| Mapper SF2 (> 384 Ko), SuperGrafx (VPC, 2ᵉ VDC) | absents (modulo des pages) | **Banque** |
| Multitap | absent | **Sonde** |
| Instance unique (pas de préfixage) | 2 instances `dp_pce2_` (0.56), partage par phase | file de fourches partagée (F3) |
