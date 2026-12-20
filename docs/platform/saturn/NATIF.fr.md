# NiGHTS sur PC, de la couverture au rejeu

Le lecteur actuel se lance avec
`/home/m/dev/memscan/output/nights/aot10/native-2649463/jouer.sh`.
Ce script local utilise le CUE et le BIOS existants. La procédure ci-dessous
reconstruit un lecteur sans dépendre de ce script. Les commandes Bash
s’enchaînent dans le même terminal. Les disques, le BIOS et les sorties
restent hors Git.

## 1. Construire les outils et choisir le disque

Prévoir deux dépôts voisins, CMake, Ninja, un compilateur C/C++ et SDL2.
Vulkan est facultatif. Utiliser m0boy à partir de `8abee05`.
Conserver toutes les pistes BIN avec le CUE.

```bash
set -eu
cd /home/m/dev/memscan
root=$PWD
m0=$(realpath ../m0boy)
cmake -S "$m0" -B "$m0/build-nolto" -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build "$m0/build-nolto" -j4 --target m0recomp
cmake --build build-nolto -j4 --target deepeel
dp="$root/build-nolto/deepeel"
rc="$m0/build-nolto/bin/m0recomp"
export DEEPEEL_TASDB="$root/build/tasdb"
cd output/nights
cue="Nights into Dreams... (USA) (with 3D Control Pad) (RE).cue"
bios="$m0/roms/saturn/Sega Saturn BIOS v1.00a (1995)(Sega)(US)(M6).bin"
test -r "$cue" && test -r "$bios"
work=$(mktemp -d "$PWD/native.XXXXXX")
base="$PWD/aot10/archive-2649463/final/coverage.sh2"
```

Le répertoire deepeel `build-nolto` est déjà configuré sur cette machine.
Sur une nouvelle installation, le configurer d’abord avec
`cmake -S . -B build-nolto -G Ninja -DCMAKE_BUILD_TYPE=Release` depuis la racine.

## 2. Couverture initiale

Pour conserver la campagne arrêtée, passer directement à la section 3.
Son archive contient les observations et la fusion finale après inférence.
Dans `aot10/archive-2649463`, vérifier les deux avec
`sha256sum -c SHA256SUMS` puis `sha256sum -c FINAL.sha256`.
Les deux cartes comptent 3 288 268 octets connus sur 17 233 276,
dont 105 332 de code. Le profil de mots SH-2 est identique.

Pour une **nouvelle** campagne, utiliser un répertoire neuf et la base
TASVideos locale (la synchroniser au besoin avec `"$dp" tasdb sync`).
La publication 3810M compte 69 997 trames. La résolution par l’API
est obligatoire. Le duo exécute le film sur 10 000 trames et l’attract.
Attendre la publication de la fusion finale après arrêt.

```bash
"$dp" tasdb emu *21*.bin 69997 --id 3810M
DEEPEEL_SAT_TAS_ATTRACT=1 DEEPEEL_MOVIE_STOP_FRAME=10000 \
DEEPEEL_AUTO_ECHO=1 DEEPEEL_SAT_CART=backup \
"$dp" saturn explore "$cue" --live-coverage --movie-id 3810M \
  --bios "$bios" --no-build --no-dasm --out "$work/duo" >"$work/duo.log" 2>&1
base="$work/duo/coverage.sh2"
```

`coverage.bin` contient la carte du jeu. Le pourcentage de code de cette
carte ne mesure ni la vitesse ni la part des instructions compilées.
`coverage.sh2` décrit les mots d’instruction rencontrés. Le générateur
sélectionne les instructions séquentielles prises en charge.

## 3. Compiler et jouer

```bash
compile_saturn() {
    local out=$1
    shift
    "$rc" --system saturn --target desktop --coverage "$base" "$@" -o "$out/gen" "$cue"
    cmake -S "$out/gen" -B "$out/build" -DCMAKE_BUILD_TYPE=Release
    cmake --build "$out/build" -j4 --target saturn_host
}
compile_saturn "$work/v1"
"$work/v1/build/saturn_host" "$cue" --bios "$bios" --window
```

La fenêtre ouvre le son et les contrôleurs. La NVRAM reste à côté du CUE.
`--bios` est facultatif : sans lui, le lecteur démarre avec le BIOS simulé de haut
niveau (`--bios-hle jp-1.00|us-1.00a` en choisit le profil). Sur NiGHTS ce démarrage
suffit (logo, intro et jeu observés sans BIOS, 20 décembre 2026) : le binaire se lance
à côté du disque, seul. `--bios` reste la voie exacte pour un film enregistré depuis la
mise sous tension.
Le titre SDL, y compris avec Vulkan, affiche les trames émulées par seconde
et leur rapport à 59,82 Hz en NTSC ou 50 Hz en PAL. La mesure inclut
l’attente du limiteur. `DEEPEEL_NO_PACE=1` désactive cette attente.

## 4. Enrichir et recompiler

En fenêtre, la collecte est automatique dans `<CUE>-found.code`.
Les deux SH-2 alimentent le même ensemble, y compris les slots de délai,
les instructions natives et les replis. Le fichier inclut aussi le démarrage
BIOS. Il ne contient ni PC ni chronologie des entrées. Le lecteur fusionne
les mots uniques chaque seconde en cas de changement et à la sortie normale.
Un profil incompatible est conservé et une erreur est affichée. Utiliser
des chemins distincts pour deux lecteurs simultanés. `M0_CODE=/chemin/fichier.code`
choisit la destination et active aussi la collecte sans fenêtre.
`M0_CODE=""` la désactive.

```bash
found="$cue-found.code"
head -1 "$found"   # deepeel-saturn-sh2-v1
compile_saturn "$work/v2" --coverage "$found"
"$work/v2/build/saturn_host" "$cue" --bios "$bios" --window
```

L’option répétée réunit les profils. Le test de démarrage de 60 millions
de pas a produit 2 719 mots distincts. La fusion conserve 9 448 mots
compilables, tous déjà présents dans la campagne. Une partie qui atteint
du code inédit peut enrichir le profil. Le repli reste disponible.

## 5. Rejouer et comparer

```bash
for mode in native interp; do
    opts=()
    if [ "$mode" = interp ]; then opts+=(--interp); fi
    SATURN_NATIVE_STATS=1 "$work/v2/build/saturn_host" "$cue" --bios "$bios" \
      --mute --steps 60000000 --dump "$work/$mode.ram" "${opts[@]}" \
      >"$work/$mode.log" 2>"$work/$mode.stats"
done
cmp "$work/native.ram" "$work/interp.ram"
diff -u "$work/native.log" "$work/interp.log"
cat "$work/native.stats"
```

Comparer dans le même exécutable. Les deux modes du lecteur régénéré
concordent sur les registres et l’empreinte à la trame 214. Le lecteur
initial et celui régénéré diffèrent sur le timing LDC.L/STC.L. Le premier
avait aussi passé la comparaison de WRAM haute à 600 millions de pas
avant l’ajout de la collecte. Ces essais portent sur le démarrage.

Pour rejouer les mêmes entrées déjà converties au format pad libretro,
utiliser `SATURN_PADS=/chemin/entrees.p1` devant la commande en fenêtre
(deux octets par trame, petit-boutiste). Le profil de code seul ne permet
pas de reconstituer une partie. Pour un film TAS, utiliser le rejeu deepeel
avec résolution TASVideos et capture DSY décrit dans [AVANCEMENT](AVANCEMENT.fr.md).

## Composants communs et limites

Dans m0boy, `targets/consoles/pc/pc_frontend.h` partage la création SDL
entre le frontal PC, GP32 et Saturn, et le titre de vitesse entre Saturn
et le frontal PC. Les rendus et contrôles restent propres aux machines.
`targets/common/host/m0_native_code.h` fournit la persistance des ensembles
denses et la publication du fichier temporaire aussi utilisée par GP32.
GP32 conserve sa carte ARM/Thumb par adresse. Les autres architectures
doivent encore raccorder leurs clés et leurs lecteurs de profils.

L’analyse facultative `python3 "$root/tools/saturn_film.py" "$cue" > "$work/film.jsonl"`
reconnaît onze flux FILM/Cinepak de la piste 2 sur ce disque. Les intervalles
sont semi-ouverts, en octets logiques pour `ranges` et en secteurs de piste
pour `sector_runs`. Cette analyse séparée ne modifie ni le code natif ni
la carte de campagne limitée aux 16 premiers Mio du disque et à l’image de boot.
