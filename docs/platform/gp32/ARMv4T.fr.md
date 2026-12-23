# Reprise du cœur ARMv4T

Demande du propriétaire — réécrire entièrement le CPU depuis zéro, commun
à la GP32 (ARM920T) et à la GBA (ARM7TDMI), conçu pour une recompilation
C intégrale. Actualiser ce journal et commiter chaque avancée dans les dépôts
concernés. Après chaque grosse étape, faire une pause pour repartir de ce
fichier en contexte vide. Laude travaille sur Saturn en parallèle. Commits
par chemins explicites, avec signature Co-Authored-By de l’agent.

## Repérage et documentation

Les deux dépôts ont déplacé leur guide dans docs/platform/gp32/README.fr.md
(m0boy 6bd8c06). Lire les AGENTS.md des deux dépôts. Dans deepeel, le
fichier src/mach/arm_isa.c décrit l’analyse et gp32_machine.c pilote le
runtime de ../m0boy via M0BOY_DIR. Le CPU à remplacer est dans ce second
dépôt, targets/gp32/runtime/arm920t.c. Distinguer le chemin PC gp32emu
de la machine autonome et du générateur recompiler/src/system/gp32_aot.cpp.
Ne reprendre aucun corps de fonction des anciens moteurs. Les garder comme
témoins de transition, puis retirer leurs dépendances. Pas de cible GBA
identifiée dans les sources suivies.

## Architecture et ordre de travail

Comme saturn_decode dans targets/saturn/runtime/sh2.c, exposer un décodage
pur partagé par analyse et exécution. Suivre tests/test_sh2_decode.c pour
l’exhaustivité. Décoder Thumb puis ARM vers des opérandes explicites,
sans adresse hôte. Séparer état architectural, opérations, bus et coûts.
Garder CP15 et MMU côté ARM920T, timings et bus GBA côté ARM7TDMI.
Prévoir banques, exceptions, PC visible, interworking et accès non alignés.
Le futur émetteur doit pouvoir spécialiser chaque opération en C sans
redécoder ni appeler un pas interprété. Valider les effets et sorties de
blocs sur les deux profils, y compris les interruptions et le code en RAM.
