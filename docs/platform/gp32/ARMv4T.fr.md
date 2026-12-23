# Reprise du cœur ARMv4T

Demande du propriétaire — réécrire entièrement le CPU depuis zéro, commun
à la GP32 (ARM920T) et à la GBA (ARM7TDMI), conçu pour une recompilation
C intégrale. Actualiser ce journal et commiter chaque avancée dans les dépôts
concernés. Dernière consigne du propriétaire — continuer entre les jalons et faire
une pause seulement sous 70 % de contexte restant. Laude travaille sur Saturn en parallèle. Commits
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

## Jalon 1 — décodeur Thumb et analyse de flux

Commits de documentation deepeel e67f75c6 et m0boy 6bd8c06. Requiert
m0boy 649e519 ou descendant. Le nouveau fichier
`targets/common/runtime/armv4t_thumb.h` expose `armv4t_thumb(h)` en C et C++.
Le champ imm est en octets pour les adresses. T4_NONE marque un registre
absent. Les deux moitiés de BL existent séparément. Seul thumb_flow dans
deepeel les fusionne pour l’analyse. Les encodages imprévisibles comme les
listes vides devront être traités par profil lors de l’exécution.
La classification INVALID est une décision de décodage statique.

Test m0boy en configurant targets/gp32/runtime avec CMake puis en construisant
test_armv4t_thumb et en lançant ctest -R armv4t_thumb. Les 65 536 mots sont
parcourus (classe réservée, bornes, déplacements, transferts par registre,
échantillons des autres opérandes). Test également passé sous UBSan. Une
comparaison locale avec l’ancien thumb_flow pour cinq demi-mots suivants
(0000, 4700, 4687, f800, ffff) ne change que les 112 BX à bits bas non nuls.

**État à la fin du jalon 1** — L’ancien CPU exécute encore tout. Aucun backend GBA ou nouvel
émetteur C à ce stade. Ne pas confondre l’AOT actuel, qui inclut arm920t.c,
avec la cible finale.

Compilation de deepeel réussie. Les deux tests ciblés core_gp32 et
gp32_regs_parity passent (ctest --test-dir build -R gp32).

## Jalon 2 — décodeur ARM et flux

Après deepeel 169cc57d, m0boy f3c3e65 ajoute armv4t_arm.h au runtime
commun. Les opérandes sont normalisés (dont RRX, décalage de 32, constantes
tournées, branche relative à PC+8, registres de multiplication longue).
Le champ writeback porte le bit W brut. Les instructions coprocesseur
sont décodées indépendamment de leur disponibilité sur la machine.
arm_flow et la reconnaissance d’appels composés utilisent ce décodeur.
test_armv4t_arm passe avec UBSan et CTest (conditions, recouvrements,
65 536 couples opération/immédiat). tests/test_arm_isa.c passe directement
avec UBSan. La compilation globale a rencontré une déclaration absente
de saturn_scout_read dans le chantier Saturn en cours, à laisser intact.
Prochaine étape — partager les calculs ALU et migrer les effets de registres.

## Jalon 3 — ALU et propagation des constantes

Après deepeel 556da19c, m0boy 11deef0 apporte armv4t_alu.h.
armv4t_shift renvoie valeur et retenue au bit 29. armv4t_alu renvoie
valeur et NZCV sans modifier le CPU. armv4t_pass évalue les conditions.
Les tests comparent les décalages 0 à 255 à une boucle bit par bit et
ADC/SBC à deux calculs 64 bits, signé et non signé. Les trois tests
armv4t passent. Côté deepeel, arm_effect et thumb_effect utilisent les
opérandes décodés. Les effets qui dépendent de la retenue inconnue
invalident la constante. test_arm_isa passe avec ASan et UBSan.
Reste à construire l’état commun, les exceptions, puis l’exécution.

## Jalon 4 — état architectural

Après deepeel 4e008e86, m0boy 468be48 ajoute armv4t_state.h. Les deux
modèles partagent les registres et les banques. R15 pointe sur l’instruction
à la frontière d’exécution. Fournir l’adresse fautive aux exceptions
synchrones et celle de la prochaine instruction aux interruptions.
La base haute est permise uniquement pour ARM920T. armv4t_reset initialise
à froid, armv4t_exception gère les entrées en cours d’exécution.
Les quatre tests armv4t passent, notamment IRQ Thumb interrompue par FIQ,
retour imbriqué, banques et vecteurs sur les deux modèles.
Étape suivante — exécuter les instructions décodées, avec les primitives
spécialisables par l’émetteur C et un bus séparé de l’état.

## Jalon 5 — exécution commune autonome

m0boy 44a77c5 ajoute armv4t_exec.h et armv4t_bus.h. armv4t_step lit le
bus, armv4t_run_arm et armv4t_run_thumb acceptent directement les opérandes
décodés. Les accès conservent l’adresse virtuelle pour les fautes, le bus
doit aligner la transaction. SWI et coprocesseur sont des callbacks.
Les cinq tests armv4t passent. test_armv4t_exec compare les deux entrées
sur une séquence ARM/Thumb et vérifie mémoire, exceptions et retour.
Sous ASan et UBSan, passage de tous les mots Thumb et de 250 000 mots ARM
pseudo-aléatoires par modèle. Ce balayage vérifie la sûreté d’exécution,
pas la justesse de chaque résultat. Les timings, cas imprévisibles et
différences de transferts non alignés restent à confronter aux oracles.
Compilation deepeel isolée réussie (archive du dernier commit sans les
travaux Saturn en cours, changements ARM ajoutés, cible fixtures construite).
arm_isa et core_gp32 passent, gp32_regs_parity vérifie les 12 bases.
Prochain jalon — connecter le nouveau CPU au bus GP32 et aux observateurs,
puis valider les tests historiques. L’ancien CPU est encore actif en GP32.
