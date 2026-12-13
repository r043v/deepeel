# deepeel sous Windows x86-64

Extraire toute l’archive dans un dossier accessible en écriture. Conserver
`dos_native_host.exe` et le dossier `tools` à côté de `deepeel.exe`. Depuis
PowerShell, pour explorer une ROM pendant dix secondes et écrire sa couverture :

```powershell
.\deepeel.exe explore "D:\Mes jeux\jeu.gb" --time-limit 10 --cov jeu.cov
```

L’exploration utilise les bibliothèques liées à l’exécutable (SDL2, zlib,
LZ4, libarchive). La génération d’un jeu PC demande aussi un compilateur.
Pour lancer une campagne courte suivie de la compilation :

```powershell
.\deepeel.exe "D:\Mes jeux\jeu.gb" --time 30 --out campagne
```

Le délai porte sur l’exploration. La compilation peut durer plus longtemps.
Pour les films nécessitant un BIOS CGB, définir `DEEPEEL_TAS_CGB_BIOS`
ou placer le BIOS dans `roms` à côté de l’exécutable. Aucun jeu ni BIOS
n’est fourni.

## Compilateur et SDL2

Le pilote essaie dans l’ordre `M0BOY_CC`, le dossier voisin
`toolchain\bin`, puis le PATH (gcc, cc, x86_64-w64-mingw32-gcc, clang).
Il vérifie la cible Windows x86-64 des candidats du PATH avec
`-dumpmachine`. On peut préciser `M0BOY_CXX` pour C++.
Pour SDL2, fournir ensemble `M0BOY_SDL2_CFLAGS` et `M0BOY_SDL2_LIBS`
ou conserver le dossier voisin `sdl2` avec son fichier `flags.txt`.

Si le compilateur ou les fichiers SDL2 manquent, le pilote cherche la
chaîne dans `%LOCALAPPDATA%\m0boy\toolchain-1e8b166f`. Au besoin, il
télécharge [l’archive Win64](https://github.com/r043v/deepeel/releases/tag/toolchain-win64)
avec curl.exe, vérifie son SHA-256 avec certutil et la décompresse avec tar.exe.
L’installation est verrouillée pendant l’opération. Le cache reste utilisable
hors ligne avec `$env:M0BOY_NO_DOWNLOAD = "1"`. Pour une installation
manuelle, extraire les dossiers `toolchain` et `sdl2` à côté de deepeel.exe.

## Compilation croisée depuis Linux

Installer CMake, Ninja, Python 3, curl, tar, MinGW-w64 x86-64 (GCC et G++,
threads POSIX, binutils), SDL2 et zlib statiques pour cette cible. Placer
le dépôt m0boy dans `../m0boy`. Depuis la racine de deepeel :

```bash
tools/windows-deps.sh build-win-deps
cmake -G Ninja -B build-win -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/mingw64.cmake" \
  -DDEEPEEL_WIN_PREFIX="$PWD/build-win-deps/prefix" -DCMAKE_BUILD_TYPE=Release -DDP_LTO=OFF
cmake --build build-win --target deepeel -j6
```

Le script vérifie les empreintes de LZ4 et libarchive avant compilation.
Avec Wine et la fixture générée par la construction Linux, lancer
`tests/windows_smoke.sh build-win/deepeel.exe build/tests/fix_branch.gb`.
Ajouter `CAMPAIGN=1` pour tester aussi la génération du jeu avec une chaîne
déjà installée. Le test désactive le téléchargement de la chaîne.
