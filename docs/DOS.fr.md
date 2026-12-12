# DOS : chaîne native et limite de recompilation

## Ce qui existe

`deepeel PROGRAM.EXE` explore un programme DOS avec la machine commune
(MZ/COM en mode réel, ou LE/DPMI plat via `-hle`) puis publie
`<nom>-pc-release/` :

- `dos_native_host`, binaire natif qui embarque la machine DOS de deepeel ;
- le programme DOS copié à côté ;
- `run.sh`, qui lance l'hôte sur ce programme.

C'est un **hôte natif interprété**, pas un binaire recompilé : le programme
DOS est exécuté par l'interpréteur x86 de la machine, comme le fait
`dos_host` de m0boy pour les images LE. Le test de bout en bout génère une
fixture DOS, construit cette publication et la lance :

```sh
tests/dos_native_chain.sh build/deepeel build/tests/fix_dos.exe
# steps=6 stopped=1
```

## Pourquoi pas de recompilation DOS

m0boy fournit un runtime DOS (`targets/dos/runtime`) et un interpréteur
16/32 bits, mais **aucun émetteur x86** : son recompilateur ne couvre pas
cette ISA. Écrire un traducteur x86 réel (décodage complet, segments réels,
relogements MZ/COM, services DOS/DPMI, chaînes REP, x87) est un projet
distinct ; ce n'est pas une simple configuration de plateforme.

C'est donc une **limite technique acceptée**, consignée ici plutôt que
présentée comme une recompilation. Toutes les autres plateformes de campagne
passent par `m0recomp_build` ; DOS est la seule exception, avec
`native_system = NULL` dans `src/profiles/dos.c`.

## Couverture et désync

L'exploration, la couverture, les captures DSY et `desync run --platform dos`
utilisent la même machine et le même noyau que les autres consoles. Le rejeu
reste donc alignable et comparable ; seule la dernière étape (binaire
recompilé) est remplacée par l'hôte.
