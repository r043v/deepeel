# desync — trouver où deux émulations divergent

`desync` compare deux captures DSY4 ([DSY4.fr.md](DSY4.fr.md)) de la même entrée rejouée par deux émulateurs : première trame différente,
domaine mémoire, octets, puis ce qui y a mené. Il est extrait de deepeel, qui l'utilise comme bibliothèque.

## Obtenir une capture

- **Lier `libdsy4`** : déclarer une fois les domaines (`dsy4/domain_map.h`) ou écrire les blocs avec `dp_dsy_frame` (`dsy4/writer.h`).
- **Émetteur externe** (script, correctif d'émulateur) : écrire un flux DRP1 avec le seul en-tête `dsy4/drp_out.h`, puis
  `desync ingest FLUX OUT.dsy --aligned [--platform NOM]`.
- **Cœur libretro** : `lr_dsy`. Producteurs prêts : `tools/` (BizHawk, FCEUX, Gens, Gambatte, snes9x, lsnes, bsnes, Yabause, Ymir, mGBA).

## Comparer

| Commande | Rôle |
|---|---|
| `desync A B` | première divergence d'octets, dernières trames d'état |
| `inspect A B…` | premier écart de chaque domaine, une référence contre plusieurs candidats (`--sustain N`, `--json`) |
| `hashdiff A B` | plages de trames différentes, sans décoder |
| `timeline A B --domain D` | évolution des écarts, avec décalage de trames |
| `align`, `phase` | décalage qui rapproche le mieux deux captures |
| `log A B` | journal ordonné exporté comme domaine, indépendamment des trames |
| `evdiff A.ev B.ev` | journaux d'événements horodatés : premier écart de contenu, premier écart de temps. Avec `--no-value`, ignorer le champ `v` pendant l’alignement et la comparaison pour isoler les écarts d’adresse ou de cadence. `--counts` : totaux par `(événement, cpu, a)` et première trame où les cumuls diffèrent, quand horloges et PC divergent légitimement (portage sans comptage de cycles). Seules les clés divergentes sont listées, les plus précoces d’abord ; `--persist N` ignore un écart rattrapé en moins de N trames |
| `romcopy ROM REF.bin CAND.bin` | deux vidages d’une même mémoire : signale les zones où la référence tient des octets de la ROM et le candidat non (transfert perdu ou mélangé, par exemple vers la mémoire du SPC700). Les variables, qui diffèrent dès que le temps diffère, sont écartées |
| `audible A B` | deux captures sonnent-elles pareil (portage natif contre référence) : niveau et cosinus du spectre de chaque voie du PCM (`--pcm`, `--layout u8,pad,s16`) par fenêtres de `--window` trames, suite des valeurs écrites par registre sonore (`--ports 80-9e`, à `--frame-tol` trames près, événements `--write-kind`). Seuils `--level-tol`, `--spectrum-min` (un par voie possible) ; `--from` écarte l'amorçage, `--show` détaille chaque fenêtre, `--list PORT` met les écritures d'un registre côte à côte |
| `syncpoints REF CAND` | natif recompilé par blocs contre interpréteur : journaux `sp <horloge> <pc>` ; chaque point observable du candidat (entrée de région, repli) doit être sur le chemin, instruction par instruction, de la référence. Donne le dernier point commun et la suite de la référence (`--context N`) ; un point candidat après la fin de la référence est signalé comme divergence, avec le point candidat et le dernier point de la référence. Des lignes `st <horloge> <pc>` facultatives marquent la fin de chaque tranche d’ordonnancement : présentes des deux côtés, leurs suites doivent être identiques, ce qui montre un bloc qui déborde bien avant l’interruption prise en retard. Mega Drive (m0boy) : `M0_SYNCPOINTS=ref.sp md_host --interp` puis `M0_SYNCPOINTS=nat.sp md_host` écrivent ces journaux avec D0-D7, A0-A7 et l'octet haut de SR (`M0_SYNCPOINTS_FRAMES=A:B` borne les trames) ; un drapeau perdu au retour (RTS) ressort au point suivant |
| `costs A.ev B.ev` | durée de chaque service (BIOS, coprocesseur, transfert) des deux côtés, appels appariés par contenu : lequel gagne ou perd du temps |
| `screens A B` | images de deux captures, `.scr` ou vidéos : segments concordants, décalage suivi à travers les trames de retard, divergence (`--picture BLOC:LxH`, `--range N`) ; signale les trames qui en recouvrent une autre |
| `picdiff A B --frame N` | où deux images diffèrent : lignes, colonnes, premières valeurs ; `--ppm` écrit A, B et les pixels différents côte à côte (`--picture BLOC:LxH`) |
| `blink` | clignotements et variations d'écran : PPM numérotées (`%u` + plage) ou domaine `image` DSY4 ; alternance une trame sur deux, disparition brève (`--brief N`, défaut 8), fondu/disparition lente périodique ; zones, trames, boîte, part d'écran, durée, référence comparée par fréquence, `--ppm` pour marquer les zones |
| `first`, `timing` | traces de bus (TSV) au cycle |
| `trace-cmp`, `cyclediff` | traces d'instructions |
| `ports A B` | échanges par boîte aux lettres (pilote son, coprocesseur), sans tenir compte du temps : première écriture du CPU qui diffère ou manque, valeurs qu'il lisait, réponses de l'autre processeur |
| `hw`, `spins` | historique matériel ; boucles d'attente de durée différente |
| `slips A B` | compteurs de trame tenus par le programme lui-même (trouvés seuls) et trames où un côté prend du retard sur l'autre |
| `explain SESSION` | origine de la première divergence d'une session de deepeel |
| `info`, `pack`, `image`, `sectors`, `events`, `ingest` | examiner, redécouper, extraire, convertir |

Chaque commande sans argument affiche ses options. Pour une divergence qui n'est pas la première intéressante :

- `--baseline` ignore les octets déjà différents à la première trame comparée ;
- `--persist N` ne garde que les octets différents pendant N trames de suite ;
- `--ignore bloc:début-fin`, `--domain NOM` restreignent la comparaison ;
- `--offset-a`, `--offset-b`, `--lag-b`, `--search N` corrigent un décalage de trames.

`run`, `watch`, `masks`, `gb-boot`, `saturn-video`, `lr-feed` et les commandes `*-reference` pilotent un émulateur : elles sont relayées à
deepeel, trouvé par `DEEPEEL=/chemin` ou le `PATH`.

## Bibliothèques

| Cible CMake | Contenu | Dépend de |
|---|---|---|
| `libdsy4` | écrire et lire DSY4, plan de domaines, types nommés, journal d'événements, DRP1 | zstd |
| `libdesync` | comparateurs | `libdsy4` |
| `desync_decode` | décodeurs des machines connues (`dp_dsy_decoders_builtin`) | `libdesync` |
| `desync_cli` | les sous-commandes, en fonction (`dp_desync_main`) | `desync_decode` |

`libdsy4` et `libdesync` ne connaissent aucune machine. Ce qui est propre à l'une d'elles est un `DpDsyDecoder` (`desync/decode.h`) que le
programme enregistre. Une plateforme nouvelle n'en a pas besoin : ses domaines suffisent.

```cmake
add_subdirectory(../desync desync EXCLUDE_FROM_ALL)
target_link_libraries(mon_emulateur PRIVATE libdsy4)
```

Les enquêtes menées avec l'outil restent dans la documentation de deepeel.

### Retours du 68000
Avec `--m68k-rom chemin.bin`, la comparaison cherche dans les mots longs divergents
de WRAM des adresses de retour possibles après BSR court ou long de 16 bits ou JSR absolu long.
La ROM doit être linéaire et commencer à l’adresse zéro. Chaque ligne indique le côté,
le décalage en RAM, le site d’appel, sa cible et le retour. Une donnée peut aussi
ressembler à une adresse de retour. Ces indices ne changent pas le verdict.

Quand les deux captures contiennent la même adresse de retour, l’outil examine aussi
les registres empilés par un premier `MOVEM.L …,-(A7)` à l’entrée de la routine.
Si un `MOVEQ` puis un `ADD.W` précèdent immédiatement l’appel, il exprime la différence
du mot bas en pas entiers lorsque la division est exacte. Le calcul porte sur 16 bits.
Il ne mesure ni les cycles écoulés ni le nombre total de tours de boucle.

### Coût d’une boucle Mega Drive

`deepeel desync cyclediff --md-loop LOG ROM FICHIER_TABLE OFFSET PC` lit une trame
de `DP_MD_PCLOG` (numérotation à partir de zéro). OFFSET et PC sont hexadécimaux.
Le fichier doit contenir à cet offset les 65 536 coûts de base de Genesis Plus GX,
un octet par opcode en horloges maîtresses. La ROM est linéaire et en grand-boutiste.

Chaque passage au PC choisi ouvre un tour. Le rapport compare les cycles 68000
entre deux passages au total de la table divisé par sept. Il vérifie aussi chaque
intervalle du dernier tour partiel. Un passage suffit si `--until PC` désigne la fin du segment. Sinon, il faut au moins deux passages.
Le calcul ajuste MOVEM, les décalages et rotations immédiats et DBF
(branche prise si le PC suivant diffère de PC + 4). Les autres coûts variables,
interruptions et attentes du bus peuvent produire des écarts. La comparaison
rejoue le chemin observé dans la table sans mesurer l’exécution de la référence.

Pour une rafale VRAM en affichage actif H40, ajouter `--vram-h40 DEBUT:FIN`
(plage inclusive de PC hexadécimaux exécutant des `MOVE.L Dn,(An)` vers le port).
Le modèle suppose une FIFO vide à l’entrée, deux créneaux par mot et aucun autre
accès au port. Il teste les sept phases initiales sur une seule trame, sans
`--wait` ni `--wrap`. GPGX facture l’instruction après les écritures.
`--vram-h40-late` place les écritures après ce coût pour tester l’ordre inverse.
Le premier horodatage incompatible avec toutes les phases arrête le contrôle.

Pour vérifier une attente fixe à chaque exécution du PC choisi, ajouter
`--wait N` (horloges maîtresses décimales) et `--until PC` (premier PC de sortie
en hexadécimal, exclu). Pour plusieurs traces consécutives concaténées, préciser
`--wrap C`, durée entière en cycles 68000 ajoutée à chaque recul du compteur.
Si la durée comporte une fraction de cycle, utiliser à la place `--wrap-master 896040`
pour une trame NTSC GPGX de 262 lignes de 3 420 horloges maîtresses. Dans ce mode,
les positions et durées sont en horloges maîtresses. Une durée non divisible par sept
active la vérification de phase même sans attente. Les deux options supposent une
durée constante et un recul visible entre les trames.

L’outil cherche un reste initial de 0 à 6 horloges qui explique tous les
horodatages tronqués en cycles 68000. Un résidu cumulé de +3 est compatible
avec un reste qui passe de 5 à 2. Une seule erreur peut invalider tous les
horodatages suivants. Le rapport indique le premier point incompatible.

Pour répartir un même délai sur plusieurs instructions, répéter
`--wait-at PC` avec `--wait N`. Les PC hexadécimaux indiqués (64 au maximum)
remplacent le PC d’entrée pour le calcul des attentes. Le compteur `untaken_bcc`
indique les branches conditionnelles non prises reconnues par le PC suivant.
Lorsque la cible d’un déplacement sur 16 bits est aussi l’instruction suivante,
le chemin est ambigu et le calcul conserve le coût de base.
