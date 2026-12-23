# Reprise du cœur ARMv4T

Demande du propriétaire — réécrire entièrement le CPU depuis zéro, commun
à la GP32 (ARM920T) et à la GBA (ARM7TDMI), conçu pour une recompilation
C intégrale. Actualiser ce journal et commiter chaque avancée dans les dépôts
concernés. Dernière consigne du propriétaire — continuer entre les jalons et faire
une pause seulement sous 70 % de contexte restant. Laude travaille sur Saturn en parallèle. Commits
par chemins explicites, avec signature Co-Authored-By de l’agent.

## Décision du propriétaire — suppression de l’ancien interpréteur

Le remplacement doit être intégral et écrit depuis zéro. Aucun code
externe, copié, adapté ou intégré comme dépendance du CPU. Aucune
reprise de code des anciens moteurs. Les spécifications matérielles
servent de référence. Les anciens moteurs peuvent uniquement servir
de témoins temporaires pour comparer des résultats.

Le chantier sera terminé quand le runtime, les projets générés, les
chemins PC et AKA et les reprises après sortie de bloc fonctionneront
sans l’ancien interpréteur ni gp32emu. Le code historique devra alors
être supprimé du dépôt. Les jalons 17 à 21 restent transitoires car
le C émis dépend encore de fonctions de l’ancien interpréteur.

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

## Jalon 6 — cœur actif dans deepeel et le runtime GP32 autonome

m0boy 97b4606 requis. Le CMake de deepeel définit M0_GP32_ARMV4T pour
deepeel_gp32. Le runtime autonome le définit pour m0_arm920t quand les
en-têtes communs sont présents et qu’il n’y a pas d’AOT. arm920t.c exclut
alors son ancien décodeur, ses opérations et son pas CPU. L’adaptateur neuf
arm920t_v4t.inc raccorde le bus, la prédication et la trace, les interruptions,
SWI HLE et CP15. Les fonctions historiques de MMU, caches, tampon d’écriture
et CP15 sont encore utilisées. À ce jalon, le pont importait et exportait l’état à chaque
instruction pour maintenir le format de sauvegarde existant (gp32_state.c
sérialise la structure S3c2400). Voir la suppression de cette copie au jalon 11.

Les dix tests CTest du runtime autonome passent, y compris les anciens
tests ARM920T et S3C2400. Deux corrections de fautes de données ont été
nécessaires pour SWP et LDM avec base dans la liste. Compilation isolée
de deepeel en Debug réussie avec le nouveau chemin (symboles gp32_import
et armv4t_run_arm vérifiés). arm_isa et core_gp32 passent. Parité des
12 bases de registres vérifiée séparément avec tests/gp32_regs_parity.py.
La compilation isolée a son dossier dans /tmp/dp-arm-isolate-path pour
cette session seulement. Le build courant du dépôt ne reflète pas ces
changements. Pour reproduire, configurer CMake avec M0BOY_DIR, construire
les cibles fixtures, test_arm_isa et deepeel, puis lancer
`ctest --test-dir build -R 'arm_isa|gp32' --output-on-failure`.

## Jalon 7 — alignement et transferts bancarisés GP32

Dans m0boy, 6207cf9 rétablit la convention du runtime historique pour
LDRSH impair. Avec CP15.A à zéro, le bus GP32 demande une lecture d’un
octet signé à l’adresse effective. Le cœur commun lisait auparavant le
demi-mot aligné. Avec A à un, la demande reste sur deux octets pour que
le contrôle d’alignement déclenche le Data Abort avant lecture. Le profil
ARM7TDMI conserve sa règle. La valeur obtenue sans contrôle est un choix
de compatibilité pour un cas imprévisible, sans validation sur silicium
([manuel ARM, alignement ARMv4 et ARMv5](https://support.arm.com/documentation/ddi0406/cb/Appendixes/ARMv4-and-ARMv5-Differences/Application-level-memory-support/Alignment)).

Le test signed_half_test de test_arm920t.c croise ARM et Thumb, adresse
paire et impaire, A actif et inactif. Il vérifie la largeur et l’adresse
observées, le résultat signé ou la faute (FAR, DFSR, vecteur et destination
intacte). Échec reproduit avant correction. Le commit 3d93bfa ajoute
fiq_transfer_test pour STMIA et LDMIA avec le bit S en FIQ. Sans PC,
r8 à r14 proviennent de la banque utilisateur. Avec PC, le chargement
de r8 vise la banque FIQ avant restauration du CPSR et retour en Thumb
à une adresse non multiple de quatre. Les deux tests passent aussi avec
le décodeur historique compilé séparément. Les dix CTest autonomes
passent en Debug sans LTO.
Dans la compilation isolée de deepeel, arm_isa et core_gp32 passent.
Le test gp32_regs_parity ignoré par CTest passe en appel direct avec
le chemin explicite de m0boy (12 bases vérifiées, aucune absente).

## Jalon 8 — base après Data Abort (m0boy 62ad053)

Le [manuel ARM920T, § 2.2](https://documentation-service.arm.com/static/5e8e2a5b88295d1e18d381bb#page=27)
distingue la base restaurée de l’ARM920T et la base mise à jour de
l’ARM7TDMI. Le cœur commun retient pour ce dernier la variante à faute
tardive, sans présumer du câblage GBA. Voir aussi le
[manuel ARM7TDMI, p. 2-20](https://documentation-service.arm.com/static/5f4786a179ff4c392c0ff819#page=66).

Le test de LDMIA sans écriture de retour échouait sur ARM920T lorsque
le deuxième mot remplaçait la base avant une faute au troisième mot.
La base retrouve désormais sa valeur initiale. Avec écriture de retour,
l’ARM7TDMI conserve la valeur finale calculée, même pour une faute
partielle. La mise à jour précède le changement de banque du mode Abort.
À ce jalon, le bus s’arrêtait au premier refus (voir le jalon 10).

Les dix tests autonomes passent. Le test armv4t_exec couvre LDM en ARM
et Thumb, STM, LDR post-indexé et STR pré-indexé sur SP. Il vérifie
également que STR, STRT et STM de PC enregistrent l’adresse de
l’instruction plus douze sur les deux profils.

armv4t_exec passe aussi sous ASan et UBSan. Dans deepeel isolé, arm_isa
et core_gp32 passent. gp32_regs_parity, ignoré par CTest, passe en appel
direct avec le chemin de m0boy (12 bases vérifiées).

## Jalon 9 — transferts multiples réussis

Dans m0boy, `register_list_test` de `test_armv4t_exec.c` exerce onze
couples STM/LDM par profil (ARM920T et ARM7TDMI). Les opcodes ARM couvrent
IA, IB, DA et DB, avec un témoin IA sans écriture de retour. En Thumb,
les trois listes non vides placent la base en tête, au milieu ou en fin.

Avec écriture de retour, STM dépose la base initiale si elle vient en
premier dans l’ordre des transferts, la base finale sinon. LDM conserve
le mot chargé dans la base. Le cœur commun suit déjà ce comportement
décrit dans le [manuel Samsung S3C2410A, p. 126 du PDF](https://www.keil.com/dd/docs/datashts/samsung/s3c2410_um.pdf#page=126)
pour l’ARM920T et dans [GBATEK, « Strange Effects on Invalid Rlist’s »](https://mgba-emu.github.io/gbatek/)
pour ARMv4 et Thumb.

Pour une liste vide, le test vérifie un seul accès pour PC et une
variation de 64 octets de la base (IA en ARM et Thumb, DB en ARM).
À l’adresse 32, le modèle stocke 44 en ARM et 36 en Thumb. Au chargement
il saute à la cible alignée sans changer d’état. Ces cas figent les
choix de compatibilité du modèle, sans validation sur silicium GP32.

Aucun changement du moteur. Les dix CTest autonomes passent et
`armv4t_exec` passe aussi sous ASan et UBSan.

## Jalon 10 — faute en cours de transfert et pile Thumb

Le [manuel ARM7TDMI, p. 2-20](https://documentation-service.arm.com/static/5f4786a179ff4c392c0ff819#page=66)
précise que LDM et STM se terminent après un Data Abort. Le
[chapitre sur les transferts multiples, p. 4-44](https://www.ele.uva.es/~jesman/BigSeti/ftp/Microcontroladores/ARM/ARM-instructionset.pdf#page=44)
confie au contrôleur mémoire le filtrage des écritures.

Dans m0boy, `middle_abort_test` refuse uniquement le deuxième mot sur
quatre. Avant correction, les deux profils s’arrêtaient après deux accès.
Dans `armv4t_block`, l’ARM7TDMI présente désormais les deux accès suivants
au bus avec le drapeau séquentiel. Les lectures à partir du refus ne
modifient plus les registres, y compris PC. La base avec écriture de
retour avance de 16 octets avant l’entrée en mode Abort. Le profil GP32
ARM920T conserve l’arrêt au premier refus et la restauration de la base.
Le test observe les requêtes du bus, sans modéliser leur durée.

`empty_stack_test` vérifie sur les deux profils que PUSH Thumb à liste
vide décrémente SP de 64 et stocke PC + 4 à la nouvelle adresse. POP
lit un seul mot, rétablit SP et branche en Thumb sur la cible 130.
Ces résultats décrivent le modèle pour ces encodages imprévisibles.

Le test `fiq_abort_test` provoque une faute au deuxième mot de LDM
avec S en mode FIQ. Le premier mot atteint r8 utilisateur sans PC, ou
r8 FIQ avec PC. Le retour depuis Abort retrouve le mode FIQ, sa pile
et son SPSR intact. Le retour en Thumb demandé par LDM n’a pas eu lieu.

Les dix CTest autonomes passent, ainsi que `armv4t_exec` sous ASan et UBSan.
Dans deepeel isolé, `arm_isa` et `core_gp32` passent. En appel direct,
`gp32_regs_parity` retrouve les 12 bases de périphériques.

## Jalon 11 — exécution directe dans les registres GP32

Dans `arm920t_v4t.inc`, le cœur commun utilise directement `Arm920t` comme
type d’état. Les instructions, les interruptions, les SWI et CP15 accèdent
aux mêmes registres. Le changement de banque conserve SP et LR, et r8 à r12
lors du passage en FIQ ou de sa sortie. Il incrémente le compteur `effects`.
La base des vecteurs suit le bit V de CP15. Le pont avance lui-même PC
seulement lorsqu’une instruction est ignorée après prédication.

La structure sérialisée `S3c2400` reste inchangée. Le nouveau test
`gp32_state` sauvegarde en FIQ, réinitialise le CPU, recharge l’état,
revient en Thumb par SUBS puis reprend une FIQ avec les vecteurs hauts.
Pour ce scénario synthétique sans carte, les versions avant et après
suppression de la copie ont produit des fichiers identiques et chacune
a pu reprendre le fichier de l’autre sur le même hôte.

Sur cet hôte, une boucle ARM de deux instructions (ADD r0, r0, #1 puis
retour par B) exécutée par `arm920t_step` a pris 65,31 ns par pas avant
et 39,94 ns après en médiane (temps CPU, GCC 16.2.1, -O2 sans LTO,
cinq paires de dix millions de pas, r0 final vérifié). Cette mesure
locale ne prédit ni le débit d’une exploration complète ni les timings
de la console.

Les onze tests autonomes passent. Les tests `armv4t_exec`, `armv4t_state`,
`arm920t` et `gp32_state` passent également sous ASan et UBSan.
Dans deepeel isolé, `arm_isa` et `core_gp32` passent et l’appel direct
à `gp32_regs_parity` retrouve les douze bases.

## Jalon 12 — tables de pages et permissions de la MMU

Dans le runtime GP32 de m0boy, `arm920t.c` sépare la lecture des
descripteurs sur le bus, le parcours des tables et le contrôle des droits.
Le parcours ne remplace l’entrée du TLB qu’après validation du descripteur
final. Les permissions sont réévaluées à chaque traduction, y compris
lorsque le TLB fournit déjà la correspondance.

Dans `test_arm920t.c`, `page_permissions_test` croise les tables de second
niveau grossières et fines, les quatre types de descripteur, les quatre
quarts de page et les lectures et écritures utilisateur et privilégiées.
Ces 128 cas passent avant et après la refonte. Ils vérifient les données,
les fautes de traduction et de permission du domaine 3 et l’absence de
modification du registre ou du mot visé en cas de refus. Quatre essais
supplémentaires passent du dernier quart au deuxième sans renouveler
le TLB et vérifient que la lecture utilisateur devient interdite.

Les onze tests autonomes passent, ainsi que `arm920t` sous ASan et UBSan.
Dans deepeel isolé, `arm_isa` et `core_gp32` passent. En appel direct,
`gp32_regs_parity` retrouve les douze bases de périphériques. Ces essais
portent sur le modèle, sans mesure sur console.

## Jalon 13 — fautes de bus, sections et remplacement du TLB

Dans `test_arm920t.c`, 144 cas de section combinent les quatre valeurs
AP, trois réglages S/R, trois politiques du domaine 15 (interdit, client,
gestionnaire) et les lectures et écritures utilisateur et privilégiées.
Les combinaisons S=R=1 et domaine 2 restent hors de cette matrice.

Quatre essais refusent la lecture du premier ou du second descripteur,
pour une instruction ou une donnée. Ils vérifient le vecteur d’exception,
IFSR ou DFSR (0x0C au premier niveau, 0x5E au second avec le domaine 5),
FAR et l’absence de remplissage du TLB concerné.

Après 64 traductions de données, un descripteur invalide pour la 65ᵉ
laissait la victime intacte mais incrémentait la génération du TLB.
Le test de remplacement a reproduit cette invalidation inutile des
raccourcis de lecture. Dans `arm920t.c`, le compteur avance désormais
après réussite du parcours des tables. Le test répare le descripteur,
reprend le chargement et vérifie l’éviction effective de la première
section. Ce compteur est interne au modèle.

Les onze tests autonomes passent et `arm920t` passe sous ASan et UBSan.
Dans deepeel isolé, `arm_isa` et `core_gp32` passent. La vérification
directe de `gp32_regs_parity` retrouve les douze bases.

## Jalon 14 — invalidations séparées des caches et des TLB

Dans m0boy (cfd00de), split_invalidation_test lit puis exécute le même
MOV sur deux pages. Pour c7, le test modifie les octets en RAM. Pour c8,
il change les descripteurs de pages, caches désactivés. Les dix cas
vérifient les valeurs visibles avant et après le MCR, côté instructions,
données ou les deux. Une invalidation par adresse laisse la seconde page
intacte, même quand son entrée partage le même segment de cache.

## Jalon 15 — écriture différée des lignes modifiées

Dans m0boy (0b532cf), dirty_line_test couvre quinze combinaisons.
Le test modifie la première moitié de ligne, la seconde ou les deux.
Il vérifie la validité après invalidation, nettoyage ou nettoyage avec
invalidation, le nombre de mots en attente et les valeurs en RAM avant
et après vidage du tampon. Le nettoyage par index vise le segment 3,
voie 5, pour distinguer les deux champs.

Les onze tests autonomes passent en construction normale et sous ASan
et UBSan. Ces tests décrivent le modèle existant, sans modification du
moteur ni comparaison avec une console.

## Jalon 16 — remplacement et saturation du tampon

Dans m0boy (738aadb), writeback_pressure_test garde une ligne modifiée
en voie 0 puis fixe la base du cache D à 62 par CP15. Quatre lectures
suivies d’écritures sur le même segment vérifient le retour de 63 à 62,
la réécriture des victimes et la conservation de la voie verrouillée.
Trois nettoyages de lignes complètes portent le tampon à 8, 15 puis
16 mots. Le test vérifie les huit premiers mots en RAM avant vidage,
les 24 après, puis nettoie la ligne verrouillée. Les onze tests du
runtime passent en construction normale et sous ASan et UBSan.

## Jalon 17 — premières branches AOT spécialisées

Dans m0boy (95469b2), les générateurs de pages C++ et Python émettent
directement les mises à jour de PC et LR pour B et BL en ARM et Thumb.
Les deux moitiés du BL Thumb restent indépendantes. Le générateur C++
utilise les décodeurs communs, le script Python calcule les déplacements
à la génération. Les gardes conditionnelles et les sorties de page restent
en place. Le mode compact Python reste à migrer.

Sur une carte synthétique, les deux fichiers part000.c sont identiques.
Un contrôle ponctuel compare les registres et le CPSR à l’interpréteur
historique pour 11 opcodes, 16 combinaisons NZCV et trois PC, soit
528 cas. La fixture de test_gp32_native.py inclut désormais un appel
Thumb et une branche conditionnelle arrière. Le test passe avec le
générateur C++ recompilé et lié aux bibliothèques de build-nolto,
y compris les comparaisons des états natif, interprété et hybrides.

## Jalon 18 — BX et premières opérations arithmétiques AOT

Dans m0boy (fcc551c), les deux générateurs de pages émettent un appel
à exchange pour BX ARM et Thumb. Le registre source est fixé à la
génération, avec PC+8 en ARM et PC+4 en Thumb pour R15. Ils spécialisent
aussi les opérations ARM de traitement de données à constante immédiate
hors écriture du PC, ainsi que les formats Thumb 0x1800 à 0x3FFF.
Les opérandes, la rotation de la constante ARM et la source de retenue
sont déterminés à la génération. Les fonctions exchange et alu restent
celles du moteur historique, sans redécodage de l’opcode.

Sur une carte synthétique, les cinq parties C sont identiques entre C++
et Python (443 instructions ARM et 10 496 Thumb, services inclus). Un
contrôle ponctuel de 10 516 fonctions distinctes, sur 16 combinaisons
NZCV et huit jeux de registres, retrouve les registres et le CPSR de
l’interpréteur historique dans les 1 346 048 cas. Ce contrôle vérifie
l’émission et partage les fonctions de calcul avec le témoin.

Le test permanent test_gp32_native.py compare désormais les parties C
de la fixture et vérifie la spécialisation de cinq opcodes. Il passe
avec le générateur C++ recompilé et lié aux bibliothèques de build-nolto,
y compris la comparaison des états natif, interprété et hybrides.

## Jalon 19 — opérandes registre ARM avec décalage

Les générateurs C++ et Python de m0boy spécialisent les opérations de
traitement de données ARM à opérande registre, hors écriture du PC.
Le code émis appelle `shift` avant `alu` pour transmettre la retenue
du décalage sans dépendre de l’ordre d’évaluation des arguments C.
Il conserve les champs encodés pour distinguer RRX et les décalages
immédiats de 32 bits du décalage nul par registre.

Comme dans l’interpréteur, Rn et Rm lisent PC+12 si un registre donne
la distance, PC+8 sinon. La distance utilise les huit bits faibles de
Rs (PC+8 pour R15). Cette comparaison vérifie la cohérence des moteurs.
Les deux chemins partagent les mêmes fonctions de calcul.

La boucle synthétique de `tests/test_gp32_native.py` exécute désormais
`MOVS r7, r3, RRX`, `ADDS r8, pc, pc, LSL r2` et
`ADCS r9, r7, r8, LSR #32`. Le test compare les parties C des deux
générateurs et les états des exécutions native, interprétée et hybrides.

## Jalon 20 — écriture du PC et retour d’exception ARM

Les deux générateurs de m0boy spécialisent aussi les écritures du PC
par les opérations de traitement de données ARM. Le calcul de la cible
utilise les registres de la banque courante et laisse les indicateurs
intacts. Si le bit S est positionné et que le mode possède un SPSR,
le code restaure le CPSR avant d’aligner la cible avec `branch`.
Sans SPSR, il conserve le comportement de l’interpréteur historique.

Dans la boucle synthétique, `ADD pc, pc, #3` rejoint le décalage 0xA4
en ARM. Le programme sélectionne ensuite la banque IRQ et prépare un
retour en mode superviseur Thumb. `MOVS pc, lr` lit le LR de la banque
IRQ (base + 0xB7) et rejoint 0xB6. Un alignement en ARM conduirait à
la boucle piège en 0xB4. Le test exige plusieurs passages en 0xB6 puis
en 0xB8 après le retour en ARM. La passe de comptage de deux millions
de pas relève 60 606 passages à chacune de ces deux adresses.
Ce scénario prépare les registres par logiciel et ne teste pas le
déclenchement matériel d’une IRQ.

## Jalon 21 — décalages et ALU Thumb

Les deux générateurs AOT de m0boy spécialisent les décalages immédiats
(0x0000 à 0x17FF) et les seize opérations à deux registres (0x4000 à
0x43FF). LSR et ASR immédiats de champ nul décalent de 32 bits. Les
décalages par registre utilisent l’octet faible de la distance. TST,
CMP et CMN préservent la destination. MUL met à jour N et Z.

L’ancien interpréteur employait RSB avec zéro à gauche pour NEG et
renvoyait ainsi la source. Il emploie désormais SUB pour calculer
zéro moins la source, comme le moteur commun et VBA
(`src/gba/V7/GBA-thumb.h`, macro NEG_RD_RS). Le test ARM920T exige
que NEG de 8 donne 0xFFFFFFF8 avec NZCV = 1000. Il échoue sur l’ancien
code et passe après correction.

La boucle du jalon 20 passe désormais de 0xB6 à 0xBC, exécute les
trois décalages immédiats et les seize opérations, puis rejoint 0xB8
par BX. Les compteurs vérifient le passage répété sur chaque instruction.
Un contrôle ponctuel compare aussi le C émis par Python à l’interpréteur
corrigé pour 7 168 encodages, 16 combinaisons NZCV et 11 jeux de
registres. Les registres et le CPSR concordent dans les 1 261 568 cas.
Ce contrôle partage les fonctions de calcul de l’interpréteur.

## Jalon 22 — suppression de l’interpréteur historique du runtime

Dans m0boy c30aba5, `arm920t.c` ne contient plus l’ancien CPU. La machine
GP32 utilise systématiquement le cœur commun, y compris via
`cmake/machines.cmake`. La sélection M0_GP32_ARMV4T disparaît.
Les projets AOT et AKA embarquent les en-têtes ARMv4T et les liaisons
au bus GP32. Les deux générateurs de pages et les blocs de `native.py`
utilisent les opérations communes. Les instructions encore génériques
passent par le décodeur commun. La spécialisation intégrale reste ouverte.

La reprise sur opcode modifié réutilise le mot déjà lu. Le test
`gp32_aot_exits.c` exerce cette reprise en ARM et Thumb, le dernier
pas du budget et une IRQ. Il est lancé par `test_gp32_native.py`,
qui passe avec les comparaisons des parties C et des états natif,
interprété et hybrides. Les 11 tests du runtime passent. Contrôle
syntaxique C sur hôte pour les projets AKA avec et sans AOT et les
1 910 formes du mode compact. Aucun essai sur carte physique.

La bibliothèque deepeel_gp32 compile. La reconstruction du binaire
complet reste bloquée sur saturn_scout_read (voir jalon 2).
Les tests core_gp32 et gp32_regs_parity passent avec le binaire
déjà présent, ce qui ne valide pas une nouvelle édition de liens.

## Jalon 23 — retrait de gp32emu des projets PC

Dans m0boy 9f3fc2a, les projets `pc` et `desktop` sans carte de code
embarquent le même runtime ARMv4T que les projets AOT. Le générateur
ne récupère plus de sources de gp32emu et ne les modifie plus pendant
la configuration. Le frontal PC utilise SDL2 et OpenGL. Le projet
sans fenêtre produit une capture PPM, avec capture WAV facultative
et limites de pas et de trames indépendantes.

Sur une application synthétique, les deux projets compilent. Le frontal
SDL2 démarre sous Xvfb et le test sans fenêtre exécute 15 000 pas sans
exception. Le programme laisse le LCD éteint. Un test séparé de capture
convertit 100 trames stéréo à 24 kHz en 200 à 48 kHz. La comparaison
des états AOT et hybrides utilise maintenant le projet `desktop`
sans couverture comme témoin. Les 11 tests du runtime passent.

Les options historiques M0_GP32_STANDALONE_* de firmware, carte et
script intégrés ne sont plus disponibles. Le runtime accepte le BIOS
et la carte en fichiers externes. Le lancement sans BIOS utilise le
FXE du projet avec la carte montée.

### Reprise prioritaire

1. Continuer la spécialisation des opérations encore génériques sans
   redécodage dans les pages, en commençant par les registres hauts Thumb.
2. Vérifier la parité des lancements avec BIOS et carte et rétablir
   l’intégration du firmware et du script de démarrage dans le format
   autonome du runtime original.
3. ARM7TDMI est exercé sur bus de test. L’intégration d’un vrai bus GBA,
   des timings et du BIOS reste ouverte. Aucune ROM ajoutée.
