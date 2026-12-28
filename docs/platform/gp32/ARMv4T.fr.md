# Reprise du cœur ARMv4T

> Pour la GP32, les procédures de démarrage des jalons 1 à 55 sont
> historiques. Utiliser uniquement le [départ direct HLE](#jalon-56).

Demande du propriétaire — réécrire entièrement le CPU depuis zéro, commun
à la GP32 (ARM920T) et à la GBA (ARM7TDMI), conçu pour une recompilation
C intégrale. Actualiser ce journal et commiter chaque avancée dans les dépôts
concernés. Consigne du 27 décembre 2026 — documenter puis s’arrêter à la fin
de chaque étape. Claude travaille sur Saturn en parallèle. Commits
par chemins explicites, avec signature Co-Authored-By de l’agent.

**Ordre de travail à suivre : [PLAN.fr.md](PLAN.fr.md)** (il prime sur les « prochaines étapes »
écrites au fil des jalons ci-dessous).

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

## Jalon 24 — registres hauts Thumb dans les pages AOT

Les générateurs C++ et Python de m0boy spécialisent ADD, CMP et MOV
du groupe 0x4400–0x46ff. Les pages appellent l’ALU commune sans
redécoder le demi-mot. Une lecture de PC donne l’adresse de
l’instruction + 4. Une écriture de PC par ADD ou MOV passe par
`armv4t_jump` et conserve le mode Thumb. Seul CMP modifie les drapeaux.
BX conserve son traitement séparé avec changement de mode possible.

Dans `tests/test_gp32_native.py`, le programme synthétique compare
deux valeurs successives du PC puis teste le signe après ADD et MOV.
Les écritures de PC par MOV et ADD doivent chacune sauter une boucle
piège. Le profil de visites vérifie que le programme revient plusieurs
fois jusqu’au BX final.

Les 11 tests du runtime et le test natif passent après reconstruction
de m0recomp. Les deux générateurs produisent les mêmes parties C sur
cette application. Les états natif, interprété et hybrides concordent.
Un contrôle ponctuel sur hôte a aussi comparé les registres et le CPSR
du C généré par Python à ceux du cœur commun pour les 768 encodages,
avec 32 états initiaux chacun. Aucun essai sur carte physique.

## Jalon 25 — calculs d’adresse et ajustements de pile Thumb

Les deux générateurs de pages spécialisent les encodages 0xa000–0xafff
et 0xb000–0xb0ff. La base relative à PC est l’adresse de l’instruction
augmentée de quatre puis arrondie au mot inférieur. SP est utilisé tel
quel. Les déplacements sont des multiples de quatre octets. L’ajustement
de SP peut ajouter ou retrancher jusqu’à 508 octets sans modifier le CPSR.

Dans `test_gp32_native.py`, les instructions aux décalages 0xfa et 0xfc
doivent toutes deux produire l’adresse de base + 0x100. Le programme
sauvegarde ensuite SP, lui retranche 508 octets et recalcule son ancienne
valeur dans un registre. Il vérifie séparément ce calcul et la restauration
de SP avant de revenir en ARM.

Sur hôte, un contrôle ponctuel du C généré par Python a comparé les
registres et le CPSR au cœur commun pour les 4 352 encodages sur 32 états
initiaux chacun, y compris des débordements sur 32 bits. Les 139 264
comparaisons concordent. Les 11 tests du runtime passent. Après reconstruction
de m0recomp, le test natif confirme l’identité des parties C générées et
la parité des états natif, interprété et hybrides sur le programme synthétique.
Aucun essai sur carte physique.

## Jalon 26 — chargements littéraux Thumb dans les pages AOT

Pour les encodages 0x4800–0x4fff, les générateurs C++ et Python passent
le registre et le déplacement en octets à `gp32_thumb_literal`. La page
a déjà avancé R15. Le cœur commun reçoit le PC de l’instruction pour
calculer la base alignée et gérer une faute. Chaque exécution relit
le mot sur le bus GP32 sans redécoder l’opcode.

Dans `test_gp32_native.py`, les LDR aux décalages 0x116 et 0x118
lisent le même mot à 0x120 avec des déplacements de 8 et 4 octets.
Dans `gp32_aot_exits.c`, deux lectures successives voient la modification
du mot en RAM. L’observateur enregistre une lecture de quatre octets
par exécution. Quand le mot devient inaccessible, la page sort sur
exception de données. Le test vérifie le vecteur, LR, le statut sauvegardé,
FAR et DFSR, le registre destination inchangé et le budget laissé à l’appelant.

Après reconstruction de m0recomp, les 11 tests du runtime et le test
natif passent sur hôte. Les parties C des deux générateurs sont identiques
sur ce programme et les états natif, interprété et hybrides concordent.
Un contrôle ponctuel des 2 048 encodages a vérifié les arguments émis
par Python. Aucun essai sur carte physique.

## Jalon 27 — lectures et écritures Thumb relatives à SP

Les deux générateurs spécialisent STR et LDR aux encodages 0x9000–0x9fff.
La liaison `gp32_thumb_word` remplace `gp32_thumb_literal` et transmet
au cœur commun l’opération, les registres et le déplacement en octets.
Les chargements littéraux conservent PC comme base. Les accès relatifs
à SP utilisent R13 sans le modifier.

Le programme synthétique sauvegarde SP, le place en SDRAM, écrit un mot
à SP + 1 020 puis le relit dans un autre registre. Il restaure SP et
compare les valeurs avant le retour en ARM. Dans `gp32_aot_exits.c`,
le mot occupe les quatre derniers octets accessibles. Le test vérifie
l’adresse, la largeur, la valeur et le nombre d’accès observés. Il retire
ensuite ce mot de la zone accessible et vérifie séparément les deux fautes.
La page sort sur exception sans consommer le pas laissé à l’appelant.
L’écriture refusée conserve les octets et la lecture refusée conserve
le registre destination.

Un contrôle ponctuel a vérifié les arguments émis par Python pour les
4 096 encodages relatifs à SP et les 2 048 chargements littéraux.
Les 11 tests du runtime passent. Après reconstruction de m0recomp,
le test natif confirme que les deux générateurs produisent les mêmes
parties C sur ce programme et que les états natif, interprété et hybrides
concordent. Aucun essai sur carte physique.

## Jalon 28 — accès Thumb à un mot avec registre de base bas

Pour les encodages 0x6000–0x6fff, les deux générateurs transmettent à
`gp32_thumb_word` les registres et le déplacement de 0 à 124 octets.
Le générateur C++ reconnaît les LDR et STR sans registre de déplacement
(`t.rm == T4_NONE`). Les formes à déplacement par registre restent distinctes.

Le programme synthétique écrit R7 à R5 + 124, efface R6 et y recharge le
mot avant de comparer les valeurs. Dans `gp32_aot_exits.c`, l’adresse
effective est décalée d’un octet. Avec le contrôle d’alignement désactivé,
STR écrit 0x12345678 au mot aligné inférieur et LDR lit 0x78123456.
Avec le bit A de CP15 activé, chaque accès déclenche une exception de
données (DFSR = 1). Le test vérifie FAR, le retour d’exception, le budget
et l’absence de modification de la mémoire et du registre destination.

Un contrôle ponctuel a vérifié les arguments émis par Python pour les
4 096 encodages. Les 11 tests du runtime passent sur hôte.
Après reconstruction de m0recomp, le test natif confirme que les deux
générateurs produisent les mêmes parties C sur ce programme et que les
états natif, interprété et hybrides concordent. Aucun essai sur carte physique.

## Jalon 29 — démarrage autonome depuis le firmware

Les projets m0boy sans carte de code acceptent de nouveau
`M0_GP32_STANDALONE_SMC`, `M0_GP32_STANDALONE_BIOS` et
`M0_GP32_STANDALONE_BOOT_INPUT`. Le paquet PK4 complète PK3 avec le
firmware et les masques de boutons par trame LCD. SDL2 et le frontal
sans fenêtre utilisent le même lecteur. Avec le BIOS, ils démarrent
au vecteur de reset sans injecter le FXE. Sans BIOS, ils lancent le
FXE en HLE. La carte extraite au premier lancement reste en place.

Le test natif de m0boy utilise un firmware synthétique qui lit GPBDAT.
Il distingue A de B, contrôle les masques de START, la reconstruction
après changement de script et la conservation d’une écriture sur la carte.
Les 11 tests du runtime et le test natif passent sur hôte.

Avec le firmware local 1.57E et une copie de `direct.smc` en lecture
seule, les lancements sans fenêtre avec fichiers externes et avec paquet
ont produit des journaux et une image PPM identiques après 15 millions
de pas. Le runtime a compté 11 trames, 2 654 exceptions et aucun accès
rejeté, avec PC à 0x0C0177E0. La carte extraite est identique à la source.
La fenêtre a démarré sous Xvfb. Cette comparaison porte sur le début du
démarrage, sans validation du lancement du jeu ni mesure sur console.

## Jalon 30 — navigation depuis la carte SmartMedia

Avec le firmware yAnl et une copie de `direct.smc`, le
[script de navigation](pinball-yanl.txt) ouvre `GPMM` puis sélectionne
`PINBALL.FXE`. La racine contient `GAME` et `GPMM`, et Pinball Dreams est
le seul FXE de ce dernier dossier. L’ordre des entrées compte.

Pour reproduire le parcours depuis un projet PC autonome généré par
m0recomp, utiliser des chemins absolus et un répertoire de construction
neuf. Le paquet conserve la carte déjà extraite lors des lancements suivants.

```sh
cmake -S "$PROJET" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release \
  -DM0_GP32_STANDALONE_SMC="$CARTE" \
  -DM0_GP32_STANDALONE_BIOS="$YANL" \
  -DM0_GP32_STANDALONE_BOOT_INPUT="$MEMSCAN/docs/platform/gp32/pinball-yanl.txt"
cmake --build "$BUILD" --target m0_gp32_boot
(cd "$BUILD" && ./m0_gp32_boot --bundle 3000000000 ecran.ppm --frames 900 --readonly)
```

La capture à la trame 400 montre le répertoire `GPMM`, celle à 500
la sélection de Pinball Dreams et celle à 700 les crédits du jeu.
Avec le firmware officiel 1.57E, la même carte et les mêmes entrées
aboutissent à la trame 900 au message « SMC is not inserted or no game
exists ». Cette carte sans Free Launcher ne fournit aucun titre dans
`GAME` au firmware officiel. Ce témoin ne permet donc pas de conclure
à une panne de lecture SmartMedia.

La comparaison utilise une copie temporaire instrumentée du frontal
sans fenêtre. Le parcours externe charge le BIOS et la carte depuis
des fichiers et applique directement les masques par numéro de trame,
indépendamment du lecteur PK4. Le parcours autonome utilise le script
embarqué. Les deux démarrent au reset et montent la carte en lecture
seule. Pour chaque firmware, on compare les captures toutes les 100
trames, puis les registres R0 à R15, le CPSR, les 8 Mio de SDRAM et
les compteurs du journal à la trame 900.

Les éléments comparés concordent octet pour octet entre les deux
parcours pour chacun des firmwares. La carte extraite est restée
identique à sa source. Observations du runtime sur hôte à 900 trames LCD :

| Firmware | Pas | PC | Exceptions | Accès rejetés |
|---|---:|---|---:|---:|
| yAnl | 917 845 228 | `0x0C22BE94` | 1 568 048 | 2 à l’adresse zéro |
| 1.57E | 1 200 895 557 | `0x0C01A970` | 215 726 | 0 |

Le frontal autonome recompilé sans instrumentation reproduit aussi
le journal final et l’image PPM de yAnl à 900 trames (SHA-256 du PPM
`ca43e0d6c9da8cbf3083b1e9eb8c01491eef9e77830104f5a7bb968793e008e9`).
Le jeu affiche encore les crédits à cette trame.

## Jalon 31 — accès à l’adresse zéro au démarrage de yAnl

Les deux rejets du jalon 30 surviennent à la trame LCD 18, avant la
première entrée du script (310) et le lancement du jeu. Un rejeu limité
à 30 millions de pas suffit à les reproduire. Le rappel d’accès du bus
indique dans les deux cas `S3C2400_STORE`, largeur 4, région
`S3C2400_BOOT_ROM`, adresse physique zéro et `accepted = false`.

| Compteur de pas du SoC | Instruction ARM en SDRAM | PC dans le rappel | Valeur |
|---:|---|---|---|
| 27 036 343 | `0x0C026448  STR r0, [r1]` | `0x0C02644C` | `0x00000000` |
| 27 038 670 | `0x0C026618  STR r6, [r1]` | `0x0C02661C` | `0x0000004C` |

Le désassemblage de la SDRAM et un second relevé des registres confirment
que les deux séquences chargent R1 depuis `[SP, #0x20]`. SP vaut
`0x0C190350` et le mot à `0x0C190370` vaut zéro dans les deux cas.
Le PC observé dans le rappel désigne déjà l’instruction suivante.
Le bus de m0boy laisse la ROM intacte et consigne les deux tentatives.
Conserver ce diagnostic pour les comparaisons avec ce firmware.

## Jalon 32 — entrée dans une table de Pinball Dreams

Le [script yAnl](pinball-yanl.txt) prolonge le jalon 30 sans changer
les 900 premières trames. Pour le rejouer, reprendre la construction du
jalon 30 et lancer depuis le répertoire de construction :

```sh
./m0_gp32_boot --bundle 3100000000 table.ppm --frames 2450 --readonly
```

START est maintenu 16 trames toutes les 120 trames de 960 à 1680
puis START et A ensemble pendant 18 trames toutes les 60 trames
de 1800 à 1980. BAS est maintenu de 2010 à 2149 inclus, puis relâché. Les captures espacées de 100 trames donnent les
repères suivants sur cette machine émulée :

| Trame LCD | Écran observé |
|---:|---|
| 900 | Crédits |
| 1000 | Logo Logik State |
| 1400 | Titre Pinball Dreams |
| 1600 | Menu New Game / Options |
| 1900 | Écran noir de transition |
| 2000 | Table avec fusée, deux batteurs et bille dans le lanceur |
| 2200 | Bille en haut du plateau |
| 2450 | Bille en mouvement au-dessus du batteur droit |

La comparaison utilise les sauvegardes du runtime de m0boy hors dépôt.
Depuis la trame 1600, un premier essai poursuit les impulsions START+A
jusqu’à la trame 2640. À 2700, les deux modes concordent, mais la bille
est restée dans le lanceur sur les captures. Depuis la sauvegarde 2000,
le script retenu remplace les impulsions suivantes par BAS puis son
relâchement. Le défilement du plateau et le changement de position de
la bille confirment le lancement.

Le rejeu du paquet depuis le reset retrouve les captures du parcours
externe toutes les 100 trames jusqu’à 2000, y compris après la reprise
externe à 1600. À partir de la sauvegarde commune à 2000, la comparaison
porte sur les masques fournis directement au frontal externe et ceux
lus dans le paquet. Les captures à 2000, 2100, 2200, 2300, 2400 et 2450,
les journaux, les registres R0 à R15 et les 8 Mio de SDRAM finaux
concordent octet pour octet. Les deux reprises comptent 14 249 exceptions
et aucun rejet sur ces 450 trames. Le compteur de pas cumulé atteint
2 985 793 228, PC = `0x0C7B1544`, CPSR = `0x80000053`.

Depuis le reset, le frontal autonome sans instrumentation reproduit
le même compteur de pas, le PC, le CPSR et le PPM final (SHA-256
`91d192996c7a82c38f0702c63a8e02dd2c43b664f0fc756433e556e84b231958`).
Il compte 1 616 970 exceptions et les deux rejets du jalon 31.
Le témoin sans BAS retrouve également à 2700 les registres et la SDRAM
de la reprise à 1600. Ces observations concernent le runtime sur hôte.

## Jalon 33 — commandes des batteurs de Pinball Dreams

Depuis la sauvegarde à 2400 du parcours du jalon 32, chaque essai
maintient une commande pendant 20 trames LCD. Le témoin laisse tous
les boutons relâchés. Pour reproduire un essai depuis le reset, ajouter
les deux lignes de sa variante à une copie de [pinball-yanl.txt](pinball-yanl.txt)
avant la construction du jalon 30. Capturer à 2420 puis à 2440.

| Appui | Relâchement | Observation à 2420 |
|---|---|---|
| `2400f:+L` | `2420f:-L` | Batteur gauche levé |
| `2400f:+R` | `2420f:-R` | Batteur droit levé |
| `2400f:+L+R` | `2420f:-L+R` | Les deux batteurs levés |

Sur le frontal instrumenté, les pixels différents du témoin à 2420
tiennent dans un rectangle de 42 × 45 pixels à partir de (88, 172)
pour L et de (161, 172) pour R, origine en haut à gauche. LEFT et
RIGHT, essayés séparément, donnent chacun le PPM du témoin à 2420.
Après relâchement simultané de L et R, le PPM à 2440 est identique
octet pour octet à celui du témoin.

### Relance après perte de bille

Dans un essai indépendant, conserver le script du jalon 32 sans
actionner les batteurs. La bille passe entre leurs extrémités à 2520
et disparaît du plateau à 2530. Depuis la sauvegarde à 2800, comparer
le témoin sans entrée supplémentaire à cette variante du script :

```text
2800f:+DOWN
2940f:-DOWN
```

À 2900, la bille est dans le lanceur dans les deux cas. À 3000, elle
y reste chez le témoin et atteint le haut du plateau dans la variante.
Pour capturer cette trame depuis le reset, prévoir un budget de
4 000 000 000 de pas et utiliser `--frames 3000`. Les empreintes SHA-256
suivantes portent sur les PPM du frontal externe sur hôte :

| Parcours à 3000 | SHA-256 |
|---|---|
| Témoin | `6adbc78cdc77e6a1fc7fdfc02d7d2507573a716e37ee792d78ec3ceacba8037a` |
| Relance | `41fb15f14ac55287be0a9293c7ae6acfdaa260f022bb2292442c7d1468ca68af` |

## Jalon 34 — premier bus GBA du cœur commun

Dans m0boy, `targets/gba/runtime/gba_bus.c` raccorde le profil ARM7TDMI
à un BIOS fourni par l’appelant (16 Kio), aux miroirs EWRAM et IWRAM et
aux trois fenêtres de la cartouche. La carte et les attentes de WAITCNT
suivent les sections « GBA Memory Map » et « GBA System Control » de
[GBATEK](https://doc.kodewerx.org/documents/gbatek.html).

Depuis la racine de m0boy :

```sh
cmake -S . -B build -DBUILD_TESTS=ON
cmake --build build --target test_gba_bus
ctest --test-dir build -R '^gba_bus$' --output-on-failure
```

Le test synthétique démarre au vecteur zéro, rejoint la cartouche en
ARM puis passe en Thumb par BX. Il écrit 42 en EWRAM et le relit.
Les sept instructions totalisent 41 cycles de transferts dans ce modèle.
Ce compteur exclut les cycles internes, le remplissage du pipeline et
la prélecture Game Pak. Les tests couvrent aussi les miroirs de RAM,
la rupture de séquence en début de page cartouche et un réglage de WAITCNT.

## Jalon 35 — BIOS protégé, bus ouvert et mémoire vidéo

Le test `gba_bus` du jalon 34 poursuit maintenant le programme avec
deux LDR Thumb. Le premier lit à `0x4000` et retrouve `0xABCDABCD`,
le demi-mot prélu quatre octets après l’instruction et dupliqué. Le
second lit à zéro depuis la cartouche et retrouve `0x12345678`, le mot
prélu huit octets après le BX du BIOS synthétique. Le test vérifie
aussi une lecture de bus ouvert depuis l’IWRAM en ARM.

Le modèle échantillonne la mémoire au moment de la lecture de
l’instruction, sans ajouter de transfert au compteur. Il ne reproduit
pas encore les effets d’une file de prélecture sur du code automodifié.
Référence pour les lectures et les miroirs mémoire :
[GBATEK, GBA Memory Map](https://doc.kodewerx.org/documents/gbatek.html).

Le bus expose DISPCNT et GREEN_SWAP, la palette, les 96 Kio de VRAM et
l’OAM. Une écriture d’octet double la valeur dans le demi-mot de palette
ou de fond. Elle laisse les objets et l’OAM intacts. Le test couvre
le déplacement de la frontière des objets en mode 3 et le miroir
des 32 derniers Kio de VRAM. Aucun affichage n’est encore produit.

## Jalon 36 — compteurs LCD et interruptions GBA

Chaque transfert réussi fait avancer le LCD du nombre de cycles
facturés au bus. Le modèle parcourt 228 lignes de 1 232 cycles.
DISPSTAT signale HBlank à partir du cycle 1 006 de chaque ligne et
VBlank des lignes 160 à 226 incluses. VCOUNT revient à zéro après la
ligne 227. La comparaison de ligne est recalculée au changement de
ligne et à l’écriture de DISPSTAT. Référence :
[GBATEK, LCD I/O Interrupts and Status](https://dswifi.akkit.org/info/gbatek.htm).

Les événements activés dans DISPSTAT alimentent IF même quand le CPU
masque les interruptions. IE sélectionne les sources et IME commande
la ligne IRQ. Le cœur commun vérifie le bit I du CPSR avant la prochaine
instruction. Écrire un bit à un dans IF acquitte la source correspondante.

Dans m0boy, après configuration avec `-DBUILD_TESTS=ON` :

```sh
cmake --build build --target test_gba_bus test_gba_lcd
ctest --test-dir build -R '^gba_' --output-on-failure
```

Le test synthétique vérifie les seuils LCD, les requêtes simultanées,
les masques, l’acquittement sélectif et une trame de 280 896 cycles
avancée cycle par cycle. Une IRQ interrompt le mode Thumb, entre en ARM
au vecteur `0x18` et revient par `SUBS PC, LR, #4` avec le CPSR restauré.
Les deux tests passent également sous ASan et UBSan.

## Jalon 37 — cycles internes et remplissage du pipeline GBA

Dans m0boy, le LCD avance de la somme de `bus_cycles` et
`internal_cycles` pendant l’exécution. Le second compteur couvre les
chargements simples et multiples, SWP, les décalages par registre et
les multiplications selon la valeur du multiplicateur avant exécution.
Une condition ARM fausse ne coûte que la lecture de code.
Référence : [GBATEK, tables ARM et Thumb](https://doc.kodewerx.org/documents/gbatek.html).

Après une redirection, deux lectures sont facturées à destination,
la première non séquentielle, la suivante séquentielle. Le pas suivant
lit encore les octets au PC courant mais facture la prélecture à PC+8
en ARM ou PC+4 en Thumb. Ce modèle conserve les verrous du BIOS et du
bus ouvert. Il ne stocke pas les instructions préchargées et ne facture
pas de remplissage initial au reset.

Dans `gba_lcd`, HBlank arrive au cycle 1 006 pendant le cycle interne
d’un LDR Thumb en IWRAM. Le pas suivant accepte l’IRQ et facture la
lecture abandonnée et le remplissage au vecteur BIOS. Le PC atteint
0x18 au cycle 1 009 et revient en Thumb au cycle 1 012. Ce test vérifie
la latence du modèle à la frontière des instructions. Le délai de
propagation matériel de la requête reste à établir.

Les cinq tests ARMv4T et les deux tests GBA passent. Les deux tests
GBA passent aussi sous ASan et UBSan.

## Jalon 38 — séquences Game Pak et synchronisation des IRQ

Prélecture Game Pak désactivée, le cycle interne d’une multiplication
ou d’un décalage par registre rompt la séquence ROM. Le prochain accès
paie le premier délai WAITCNT. Un accès aux données rompt déjà cette
séquence, donc un LDR ne paie la pénalité qu’une fois. Un prédicat
faux préserve la séquence. La file Game Pak activée par le bit 14
reste à modéliser.

Le test `gba_sequence` exécute 29 cas synthétiques. Il amorce la lecture
puis encadre le coût de l’instruction en incluant le redémarrage de la
séquence sur le NOP suivant. Pour les couples de délais WS0 5/3, 4/3,
5/2 et 4/2, LDR depuis la pile en IWRAM coûte respectivement 10, 9, 9
et 8 cycles en ARM et 7, 6, 7 et 6 en Thumb. Les résultats LDR et MUL
sont comparés aux valeurs publiées dans les
[tables de chronométrage de la suite mGBA](https://github.com/mgba-emu/suite/blob/master/src/timing.c).
Les programmes du test sont originaux.

Le [manuel ARM7TDMI, § 2.9](https://documentation-service.arm.com/static/5e8e1323fd977155116a3129#page=69)
donne cinq cycles au minimum. Le modèle retient deux cycles de ligne
active avant acceptation à une frontière d’instruction, puis la lecture
abandonnée et deux lectures du vecteur. L’âge de la ligne progresse
même si CPSR.I masque l’IRQ. Un acquittement qui désactive la ligne
avant acceptation annule la demande. Dans le test du jalon 37, HBlank
au cycle 1 006 conduit désormais au vecteur au cycle 1 011 et au retour
au cycle 1 014. Ce choix reproduit le minimum du cœur en mémoire rapide.
Le délai propre au contrôleur GBA reste à mesurer.

Les huit tests ARMv4T et GBA passent, dont les trois tests GBA également
sous ASan et UBSan.

### Reprise prioritaire

Raccorder les temporisateurs et leurs IRQ pour comparer le délai
d’acceptation aux [tests Timer IRQ](https://github.com/mgba-emu/suite/blob/master/src/timer-irq.c).
Le rendu, les DMA et la file de prélecture restent à raccorder.
Aucun démarrage de BIOS commercial validé.

## Jalon 39 — profil GP32

Le [plan de travail](PLAN.fr.md) prend pour témoin le parcours Pinball Dreams
du jalon 32. Le dossier de sortie doit être neuf et extérieur aux dépôts.
Les entrées sont les masques de touches depuis la trame zéro, sur deux
octets de poids faible en premier. La reprise utilise l’identité de programme
1. Le fichier carte est ouvert en lecture seule.

```sh
CC=clang python3 -B tools/gp32_profile/profile_gp32.py \
  "$BIOS" "$CARTE" "$ETAT1600" "$MASQUES" "$DOSSIER" --end 2450
```

Le premier passage utilise le cœur commun, relève les PC en SDRAM et
conserve la mémoire de départ. Le deuxième compile cette carte avec CMake,
Ninja et Clang en `-O2 -DNDEBUG`, sans LTO. Sous Linux, les deux tubes de
contrôle de `perf stat` délimitent le rejeu hors chargement et export. Un
troisième binaire compte les appels génériques par opcode, après évaluation
de la condition. Le rapport trie ces appels et ajoute les replis pour
calculer la part hors C spécialisé. Les deux binaires sont comparés au
témoin octet par octet pour R0–R15, CPSR, les 8 Mio de SDRAM et les pixels.

### Ancien découpage temporel, pour comparaison historique

| Version hôte | Instructions hôte | Hôte par pas exécuté | Appels génériques | Hors C spécialisé |
|---|---:|---:|---:|---:|
| Départ m0boy f1887eb | 67 268 849 459 | 384,6494 | 44 261 967 | 25,6750 % |
| Transferts et produits spécialisés | 65 103 243 356 | 372,2663 | 286 375 | 0,5294 % |

Les quatre passages AOT finissent dans le même état que le témoin, avec
26 870 exceptions et 639 376 replis. Le dénominateur de 174 883 544 pas
excluait les attentes sautées. Le témoin exécutait 1 134 036 000 pas.
Ces mesures précèdent la consigne de synchronisation au début du VBlank.
Elles ne servent plus à valider le nombre d’instructions.

## Jalon 40 — émetteur ARMv4T commun

Le profil de départ place en tête le STM `e8a10300` (2 667 276 appels),
quatre transferts sur demi-mot (2 496 475 chacun) puis le produit
`e0010193` (2 328 708). L’émetteur C++ de
`recompiler/src/cpu/armv4t/emitter.h` fixe les opérandes des transferts
simples et multiples et des produits à la génération. Il réutilise la
sémantique du cœur commun. Les branchements avec lien étaient déjà traités.
Le profil historique résiduel est dominé par `ee070f5e` (282 112 appels).

Le projet GP32 exporté inclut les sources du générateur C++. Le pilote
Python conserve la disposition des variantes de profilage et compactes.
La génération complète de ces variantes en C++ et le raccordement de
l’émetteur à un projet GBA restent ouverts.

## Jalon 41 — premiers périphériques GBA

Les quatre temporisateurs gèrent le rechargement, les diviseurs, la
cascade et les IRQ. Les quatre DMA acceptent les déclenchements immédiats,
HBlank et VBlank, avec répétition et restauration de destination. Les
transferts sont synchrones. KEYINPUT et KEYCNT gèrent les combinaisons ET
et OU. HALT se réveille sur une source autorisée en attente, même IME à zéro.

Les modes 3, 4 et 5 produisent des lignes bitmap sans transformation.
Les quatre programmes de test GBA passent sous ASan et UBSan, détection
des fuites désactivée. Le délai fin des DMA, les transformations affines,
les autres couches et la validation sur jeu restent ouverts.

## Jalon 42 — exécution jusqu’au VBlank

Le moteur GP32 a retiré le saut des boucles d’attente, l’avancement
artificiel du compteur pendant le sommeil et le remplacement d’une boucle
de lecture de carte par une copie hôte. Les options historiques `--fast`
et `--hybrid` conservent le pas précis. Le LCD publie l’image et incrémente
le compteur de trames dès la première ligne inactive. Le test LCD vérifie
cette ligne avec et sans observation du bus. Les onze tests du runtime passent.

Comme dans `saturn_port.h` de la branche `merge-saturn`, les liens directs
réunissent le code en régions. Ici les unités réunies sont des pages de
1 Kio du même mode, jusqu’à 768 instructions par région. Une branche ARM
ou Thumb interne rejoint une étiquette C. Une entrée dynamique utilise la
table des pages. Chaque pas vérifie l’instruction en mémoire et respecte
les interruptions et le budget avant de continuer. Les registres restent
dans l’état CPU et les drapeaux sont encore calculés immédiatement.

Les accès directs à la SDRAM de `arm920t.c` existaient déjà. L’émission
les conserve via `memory` avec le chemin complet en cas de traduction,
d’observation ou de faute. Le test `gp32_aot_exits.c` contrôle les opcodes
ARM et Thumb modifiés, l’IRQ, les fautes de données et les mots non alignés.
Le test d’export `tests/test_gp32_native.py` passe aussi après suppression
de `native.py`. Il vérifie que `--found` relève l’instruction omise à
l’offset 0x34, puis que la carte fusionnée régénère une entrée pour ce PC.
Un opcode modifié en mémoire ne peut pas être reconstitué à partir de
l’image initiale. Le journal le distingue par la mention `changed`.

### Mesure au début du VBlank, trames 1600 à 2450

| Émission | Instructions hôte | Hôte par pas | Hors C spécialisé |
|---|---:|---:|---:|
| 130 pages, sauts directs internes | 417 571 533 698 | 368,2264 | 0,0816 % |
| 30 régions, sauts directs internes | 417 436 670 167 | 368,1075 | 0,0816 % |

Les deux variantes exécutent les 1 134 007 440 pas du témoin sans saut,
avec 26 870 exceptions, 639 376 replis et 286 375 appels génériques.
R0–R15, CPSR, SDRAM et pixels finaux identiques au témoin. Le gain des
régions seules reste faible. Cette trace couvre 12 092 instructions ARM,
aucune Thumb. Les tests synthétiques couvrent les deux modes. Mesures sur
hôte uniquement, avant ajout du relevé détaillé par VBlank.

### Reprise après compactage — 23 décembre 2026

Arrêt demandé par le propriétaire. Aucun commit ni publication. Les sources
modifiées sont dans les deux copies de travail, avec autorisation explicite
de modifier `../m0boy`. Le plan et `tools/gp32_profile/` sont encore non
suivis dans deepeel. Dans m0boy, inclure notamment le nouvel émetteur
`recompiler/src/cpu/armv4t/emitter.h`, `targets/gp32/runtime/emit_handlers.cpp`
et `targets/gba/runtime/test_gba_devices.c`. Ne pas inclure les données de jeu.

- Priorité GP32. Garder chaque instruction et la synchronisation au début du
  VBlank. L’émetteur Saturn consulté se trouve dans la branche `merge-saturn`
  de m0boy, fichier `recompiler/src/saturn_port.h`. Ne pas modifier Saturn.
- Les mesures sont dans `/tmp/gp39/vblank/report.txt`, `region-native/`
  et `region-count/` sous le même répertoire parent. Les fichiers temporaires
  sont locaux et peuvent disparaître. Pour reproduire, utiliser la commande
  du jalon 39 avec des entrées externes.
- A.2 reste ouvert pour les variantes Python de profilage et compactes.
  A.5 reste ouvert pour les registres locaux et les drapeaux différés.
  L’opcode générique dominant reste `ee070f5e`. La GBA en est au jalon 41.
  Aucun HLE GBA supplémentaire n’a été intégré. C et D restent ouverts.

### Vérification des 850 VBlank — 23 décembre 2026

Sur hôte, les relevés conservés dans `/tmp/gp39/b-ref` et `b-nat` sont
identiques aux 850 entrées en VBlank de 1601 à 2450. Chaque relevé contient
20 entiers de 64 bits (pas cumulés depuis la reprise, cycles, exceptions,
CPSR et R0–R15). Les deux exécutions totalisent 1 134 007 440 pas et
26 870 exceptions, avec 639 376 replis en natif. La SDRAM, les pixels,
les registres et le CPSR finaux concordent aussi.

Le profileur indique désormais la première trame et le premier champ en
écart. Vérifié sur une copie avec un bit inversé dans R15 à la trame 1700,
puis sur des traces tronquées ou prolongées. La comparaison sur ces relevés
porte sur le natif et le témoin. La variante instrumentée reste à rejouer
pour cette vérification détaillée.

La cible `deepeel_gp32` compile et les 11 tests du runtime GP32 passent.
La cible globale `deepeel` échoue dans `src/mach/saturn_machine.c` à la
ligne 391, faute de déclaration de `saturn_scout_read`.

## Jalon 43 — générateur C++ unique et séquences ALU locales

Le pilote C++ prend en charge les profils par adresse (`--count`, `--hot`),
les profils par page (`--page-profile`) et les tables compactes (`--compact`).
Le lanceur `recompile.py` conserve sa ligne de commande et ne produit plus de
C. Les variantes partagent la lecture de carte, le découpage en régions et
les contrôles de chaque pas. Les tables compactes regroupent les 4 096 entrées
ARM et les 1 024 entrées Thumb en 1 910 fonctions. Le mode mixte conserve
le répartiteur compact pour les trous dans les pages sélectionnées.

Dans une région, les séquences de deux à six opérations ALU ARM
inconditionnelles sans écriture de PC et les suites ADD, SUB, MOV, CMP Thumb
peuvent garder les résultats en variables C locales. Chaque instruction vérifie
le budget, les interruptions, la file d’écriture et le mot en mémoire.
Une lecture qui nécessite le chemin complet, une modification du code ou
le dernier pas du budget provoque la restitution des registres avant le pas
normal à la même adresse. Une entrée au milieu de la séquence reste valide.
Le CPSR reçoit le dernier résultat pertinent à la sortie. Le cœur commun
fournit les résultats et les drapeaux intermédiaires. L’élimination des calculs
NZCV inutilisés reste à la charge du compilateur.

Le test de sortie compare les quatre positions d’une suite Thumb au pas
unitaire, puis remplace SUBS par ADCS pour vérifier la retenue après CMP.
Un essai local supplémentaire sur 512 instructions ARM et 512 Thumb
pseudo-aléatoires (graine 43, 505 départs par mode, budgets de 1 à 7)
a donné 7 070 états identiques pour les registres et le CPSR.

### Mesure et arrêt demandé — 23 décembre 2026

Sur Pinball Dreams, de la trame 1600 à 2450, les 1 086 séquences locales
générées donnent les résultats suivants sur hôte.

| Variante | Instructions hôte | Hôte par pas | Hors C spécialisé |
|---|---:|---:|---:|
| Régions du jalon 42 | 417 436 670 167 | 368,1075 | 0,0816 % |
| Séquences locales du jalon 43 | 431 206 670 592 | 380,2503 | 0,0816 % |

Les deux binaires du jalon 43, natif et instrumenté, concordent avec le
témoin aux 850 VBlank et pour les registres, le CPSR, la SDRAM et les pixels
finaux. Ils exécutent 1 134 007 440 pas sans saut, avec 26 870 exceptions,
639 376 replis et 286 375 appels génériques. Le coût augmente de 3,30 %
par rapport au jalon 42. Le nouveau chemin reste donc expérimental, activé
par `--local-alu` dans le lanceur et dans la commande du jalon 39. Le
profileur reproduit à l’octet près les sources C mesurées.

La cible `deepeel_gp32`, les 11 tests du runtime et le test d’export
`gp32_native_end_to_end` ont réussi avant la mise en option. Après celle-ci,
`m0recomp` a été reconstruit. Le dernier test d’export et les mesures
`default-native`, `default-count` et `inline-native` ont été interrompus
à la demande du propriétaire. À la reprise, relancer le test d’export et
mesurer le défaut actuel avant d’attribuer le surcoût aux variables locales.
Le forçage de l’intégration de `memory_fast` est une hypothèse étudiée
uniquement dans `/tmp/gp39/inline-code`. Aucun résultat validé pour cet essai.

Commits locaux de `../m0boy` associés à cette reprise : `77b59f9` (GBA),
`c2620f0` (GP32 et ARMv4T) et `3909198` (export). Les fichiers temporaires
`/tmp/gp39/{b-ref,local-native,local-count}` contiennent les mesures.
Conserver les données de jeu hors des dépôts. A.2 est terminé et A.5 reste ouvert.

## Jalon 44 — régions en C et ancien interpréteur retiré

L'émetteur est partagé par la GP32 et la GBA (`recompiler/src/cpu/armv4t/{emitter,regions}.h`). Mesure sur le même
parcours de Pinball Dreams (trames 1600 à 2450, hôte PC, `tools/gp32_profile/profile_gp32.py`) :

| Variante | Hôte par pas | Hors C spécialisé |
|---|---:|---:|
| Départ de la reprise | 366,8785 | 0,0816 % |
| Jalon 44 | 246,3002 | 0,0816 % |

Les 850 VBlank comparés sont identiques. Rien n'a été mesuré sur console. A.5 reste ouvert.

## Jalon 45 — suites sous un seul contrôle

Même parcours et même lanceur qu'au jalon 44. Chaque ligne reprend la précédente.

| Étape (commit m0boy) | Hôte par pas |
|---|---:|
| Jalon 44 | 246,30 |
| Registres lus sans rattraper tous les périphériques, deux compteurs par instruction (`d69475a`) | 174,77 |
| Ligne d'instructions gardée après une écriture, lectures non cachées sans nouvelle traduction (`1c6ccba`) | 149,22 |
| Suites d'opérations sur registres, branchement direct final compris | 123,13 |

Une suite tient dans une ligne de 32 octets du cache d'instructions. Rien n'y peut lever un signal ni changer la
ligne : un seul contrôle (ligne, mots, budget) vaut pour toutes ses instructions. S'il échoue, chacune repasse par son
propre pas. L'option `--local-alu` du jalon 43 est retirée ; les versions `--hot` et `--compact` gardent une seule
copie de chaque instruction.

À chaque étape, les 850 VBlank comparés, la SDRAM, les pixels et les registres finaux sont identiques, et le code
hors C spécialisé reste à 0,0816 %. Avant les suites, la variante sans division (`-DM0_GP32_DIVIDE=0`) coûtait
149,2250 contre 149,2227, avec les mêmes états. Ces nombres viennent d'un PC : rien n'a été mesuré sur console.

## Jalon 46 — statut, SWI et CP15

m0boy `a3b62a7`. Les deux cibles utilisent le même émetteur pour MRS/MSR,
SWI ARM et Thumb, MCR/MRC. Les deux modes d'exécution partagent les
fonctions du cœur pour les interruptions logicielles et le coprocesseur.
La GBA garde le PC implicite entre branches. Avant un SWI, le C émis doit
donc matérialiser PC+2 ou PC+4 pour le retour BIOS. Sans cela, Super Mario
Advance 2 divergeait dès la trame 87.

Pinball Dreams, protocole du jalon 39, carte SDRAM seule, 1 134 007 440 pas
et 26 870 exceptions. Sur la même machine, la référence avant modification
coûte 139 342 505 222 instructions hôte. Après modification, 139 314 783 068,
soit 122,8517 par pas. L'écart de coût est faible. Les 850 VBlank, R0–R15,
CPSR, pixels et SDRAM sont identiques au témoin, sans saut de pas. Les
12 092 instructions ARM de la carte ne contiennent plus d'appel au
gestionnaire générique. Il reste 639 376 replis (0,0564 %). La première
mesure a réutilisé les quatre parties de C identiques à la référence et
recompilé la cinquième.

Le binaire instrumenté écrit les couples PC et motif/mode dans
`counted/fallback.bin` (8 octets par repli). Le lanceur vérifie le total et
classe les fréquences dans `fallback.txt`. Sur ce parcours, les 639 376
replis concernent 84 PC ARM hors carte, tous dans le BIOS entre 0x18 et
0x24b8. Aucun mot modifié ni réveil interprété. Le vecteur IRQ 0x18
intervient 26 025 fois. Étape suivante, inclure le firmware fourni dans
la carte du profil.

GBA, sans entrée et avec BIOS HLE, les traces des 300 premières trames de
Super Mario Advance 2 concordent, 22 670 535 pas, zéro repli, mêmes
empreintes d'état, d'image et de son. Les trois parcours synthétiques de
400 trames (HLE, SWI Thumb de racine carrée, BIOS minimal) concordent
aussi. Ils modifient du code en RAM et conservent respectivement 3 216,
3 190 et 3 615 pas interprétés. Tests C ARMv4T et GBA passés. Les parcours
synthétiques ont été compilés directement avec l'émetteur et le runtime.

## Jalon 47 — inclure le BIOS GP32 dans le profil

Le rejeu interprété écrit désormais `image.bin` (8 Mio de SDRAM suivis des
512 Kio du BIOS fourni) et une directive `bios 800000 00000000`. Le
générateur existant sait reloger cette partie à zéro. L'image et le C
produits restent hors dépôt. La carte atteint 12 176 instructions ARM
contre 12 092. Aucun gestionnaire générique dans les cinq parties de C.
Avant ajout du BIOS, la reconstruction complète du jalon 46 a confirmé
122,8515 instructions hôte par pas et 0,0564 % hors C spécialisé.
Avec BIOS, le natif exécute 1 134 007 440 pas, 26 870 exceptions et **zéro
pas interprété**. Les 850 VBlank, registres, CPSR, SDRAM et pixels concordent
octet par octet. Perf donne 139 029 484 800 instructions hôte, soit 122,6002
par pas. Le passage instrumenté supplémentaire est encore en cours à la pause.

## Jalon 48 — versions du code GBA réécrit

m0boy `bd94c45`. Le profil garde tous les mots distincts d'un même couple
adresse et mode. Le C sélectionne la version après une seule lecture
d'instruction. Un mot neuf reste observable par `--code` et réinjectable
avec `--coverage`. Le réveil de Halt peut repartir dans la région native.
deepeel conserve les versions dans le profil RAM, avec priorité aux visites
naturelles sur les suppositions forcées et verrou partagé entre travailleurs.

Sur 400 trames synthétiques, les 256 valeurs à 0x03000004 sont recompilées.
HLE, SWI Thumb et BIOS minimal donnent respectivement 202 895, 201 345 et
208 499 pas, zéro interprété dans les trois cas, traces identiques au témoin.
Avec le BIOS minimal, les 399 derniers replis provenaient du réveil.
`tests/test_gba_native.py` est passé avant la dernière extraction des
fonctions communes de stockage des versions. La carte privée d'une valeur
provoque à nouveau des replis et conserve l'état attendu.

## Jalon 49 — boucles natives jusqu’au prochain événement

Dans m0boy (`78e2ec4`, base `bd94c45`), les deux émetteurs produisent des expressions
C sur des variables locales et une boucle native pour les attentes reconnues.
Aucun PC de jeu n’est codé en dur. Chaque tour exécute les opérations du
programme et compte tous ses pas. Une IRQ ou un DMA peut changer la suite
avant la ligne suivante, donc la première échéance matérielle reste prioritaire.

- GP32, pour une lecture ARM alignée suivie d’opérations sur registres et
  d’un retour conditionnel dans la même ligne de cache, on valide les mots et
  la traduction non cachée. Le S3C2400 indique pendant combien de cycles le
  compteur LCD reste stable. Les lectures qui exigent un accès au bus et les
  tours qui dépassent le budget gardent leur chemin individuel.
- GBA, les suites Thumb en ROM partagent le calcul de prélecture de la
  cartouche. Une boucle qui lit un demi-mot en IWRAM, DISPSTAT ou VCOUNT
  peut garder sa valeur jusqu’au prochain événement. Les tours sortants,
  les accès observés et la prélecture créditée de mGBA gardent le chemin
  individuel. Le remplissage après branchement peut réunir deux lectures
  si aucun événement ne les sépare.

| Parcours AOT | Pas ARM/Thumb | Instructions x86 après | x86/pas avant | x86/pas après | Baisse |
|---|---:|---:|---:|---:|---:|
| GP32, Pinball Dreams, trames 1600 à 2450 | 1 134 007 440 | 66 729 167 171 | 122,60 | 58,84 | 52,0 % |
| GBA, Super Mario Advance 2, 300 trames | 22 670 535 | 1 803 054 338 | 147,44 | 79,53 | 46,1 % |

`perf stat -e instructions:u` compte aussi le travail des périphériques.
GP32 reprend le protocole du jalon 47, Clang -O2, rejeu seul. Les 850 VBlank,
les 26 870 exceptions, les registres, le CPSR, la SDRAM et les pixels concordent.
GBA utilise Clang -O3 -march=native, BIOS HLE, sans entrée, processus entier
sans écriture de trace. Le témoin avant modification coûtait 3 342 617 741
instructions. Une passe séparée compare les traces trame par trame. Aucun
pas interprété sur ces deux parcours. Les gains dépendent du temps passé
dans les boucles d’attente.

Pour Zelda A Link to the Past, la base TASVideos identifie la publication
2139M, VBA-RR v24, 19 004 trames. Avec les entrées de ce film, BIOS HLE et
`--eeprom-cycles 0`, le natif et le cœur interprété antérieur produisent la
même trace sur ces 19 004 trames, 802 773 626 pas, zéro repli, mêmes empreintes
finales d’état, d’image et de son. La carte vient de ce même parcours.
Ce contrôle de non-régression conserve aussi le [décalage connu avec
VBA-RR](../../EMULATEURS.fr.md) vers la trame 8 600.

Pour The Minish Cap, publication 6214M (BizHawk 2.9.1 selon la base
TASVideos), les 1 200 premières trames avec BIOS de la console,
`--mgba-prefetch 1 --eeprom-cycles 115000`, concordent avec le même témoin
interne, 50 570 031 pas et zéro repli. Le film complet et la comparaison
directe aux émulateurs de publication n’ont pas été refaits à ce jalon.

Les 16 tests C des deux runtimes, les trois parcours synthétiques GBA de
400 trames (HLE, racine carrée, BIOS minimal) et les quatre tests deepeel
`core_gp32`, `core_gba`, `gp32_regs_parity` et `gba_regs_parity` passent.

## Jalon 50 — mise en veille sans BIOS et carte de démarrage GBA

Le mode HLE doit pouvoir exécuter le programme sans fichier BIOS. Dans
m0boy `96d8e68`, `CustomHalt` passe par le même mécanisme de veille que
`Halt` et `Stop`. Une écriture ordinaire de HALTCNT depuis le PC de la
cartouche était ignorée par la protection du bus. Cette protection reste
active. Le service utilise le bit 7 de r2 pour choisir la veille.

Sur une instruction SWI en tête de cartouche, on mesure les cycles suivants
dans le cœur avec BIOS local, puis en HLE. La reprise immédiate du test
exclut la durée passée en veille. Les deux modes concordent.

| Service | ARM entrée | ARM retour | Thumb entrée | Thumb retour |
|---|---:|---:|---:|---:|
| Halt | 48 | 81 | 45 | 72 |
| Stop | 45 | 78 | 42 | 69 |
| CustomHalt | 44 | 77 | 41 | 68 |

Avant correction, les deux premiers appels entraient en veille 11 et 14
cycles trop tard et le troisième revenait sans dormir. Le test
`test_gba_parts` contrôle également le PC de retour, le mode et r2.

En présence de `--bios`, la carte `--code` de deepeel omettait les
instructions visitées après la fin de l’image cartouche, là où le noyau
range le BIOS. Le fichier indique maintenant les mots ARM et Thumb
observés, avec le décalage sur 32 bits utilisé par le runtime. La taille
et l’empreinte restent celles de la cartouche. Le profil RAM reste séparé.
Le test `core_gba` vérifie le passage ARM → Thumb → cartouche avec un
BIOS synthétique. Les cartes avec BIOS contiennent donc des mots du
fichier fourni localement et doivent rester hors dépôt.

Sur The Minish Cap, sans BIOS, la fusion de la carte autonome et du profil
des 12 000 premières trames de 6214M donne 974 entrées ARM et 25 829 Thumb.
La trace native concorde avec le témoin HLE du jalon 49 sur 518 791 809
pas, sans repli. La carte autonome seule est bornée à 3 000 000 de pas du
noyau, avec `--no-closure --random 0 --attract-frames 250 --max-steps 2000000`.
Avec les mêmes budgets et le BIOS, les 3 004 entrées exécutables exportées
sont toutes dans le BIOS, dont 2 435 naturelles et 569 forcées. Pour ce
budget, démarrer en HLE permet donc aussi d’explorer la cartouche.

### Pause et reprise après le jalon 50

**Prochain travail demandé** — [générer le natif temporaire dès la couverture
minimale et l’utiliser dans la même exploration](PLAN.fr.md#reprise-prioritaire--natif-temporaire-pendant-lexploration).
Le plan détaille les points d’entrée, les preuves attendues et les commandes
pour relever les calculs en cours. Le basculement automatique reste à réaliser.

La base TASVideos identifie la publication 6214M, BizHawk 2.9.1, **286 444
trames**. Les masques employés concordent avec toutes les lignes d’entrée
du BK2. Réglages des deux modes de démarrage pour ces essais
`--mgba-prefetch 1 --eeprom-cycles 115000`. Avec BIOS, le natif du jalon 49
limité à la carte des 1 200 premières trames a terminé les 13 891 746 710
pas, dont 2 885 643 807 interprétés (20,7724 %). La carte des manques
contient 171 692 entrées. L’exploration autonome HLE en apporte déjà 630
qui manquaient à ce profil initial. La fusion des deux cartes autonomes,
du profil initial et des manques donne 1 842 entrées ARM et 184 921 Thumb.
Le rejeu de cette fusion et les contrôles longs sans BIOS restent à vérifier.
La trace initiale avec BIOS concorde intégralement avec le témoin interprété, ainsi que les empreintes finales d’état, d’image et de son.

## Jalon 51 — natif temporaire GBA

Le 26 décembre 2026, sous Linux, `gba explore` démarre un compilateur en
arrière-plan par source partagée entre clones. À la 64e visite du même
triplet (PC, mode, mot), il retient les opérations que `LocalAlu` de
m0boy sait émettre sans cycle interne supplémentaire. Ce seuil expérimental
écarte les instructions de démarrage peu répétées. Les demandes sont groupées
pendant 2 ms, par lots de 128 au plus. La table de 16 384 entrées sonde
huit cases et signale sa saturation. Le compilateur C et les en-têtes
ARMv4T doivent rester accessibles aux chemins de construction. Un échec est
signalé et laisse les instructions manquantes au cœur commun.
`DP_GBA_NO_NATIVE=1` rétablit le chemin témoin.

Chaque fonction publiée atomiquement reste chargée jusqu’à la fermeture du
dernier clone. Les fichiers temporaires sont retirés après chargement.
Le bus traite les IRQ avant la lecture et avance pendant celle-ci. Le mot
est vérifié après cette avance pour tenir compte du DMA. Un échec de
recherche passe à `gba_fetched` au même PC sans repayer la lecture. Les
conditions, copies, événements, budgets et fourches restent sous le contrôle
du noyau. Aucun pointeur de module dans les états. Une reprise recompile
selon les mots rencontrés. Les deux machines écrivent déjà les pages
dans leurs fichiers d’état via `state_write`. L’option `--snap-first`
décrite dans la note Windows est absente de cet arbre.

`ctest --test-dir build -R gba_live_native -V` compare les cartes et les
profils RAM, avec un travailleur puis deux (attract et jeu). La fixture
multiboot alterne ARM et Thumb et remplace ADD #1 par ADD #2 à la même
adresse après 131 072 tours. Deux modules sont chargés. Un film synthétique
permet de comparer les 16 registres et le CPSR aux trames 40, 80 et 120,
puis de repartir de la trame 40 avec un magasin de pages neuf.

Sur trois paires de parcours HLE de 120 trames à un travailleur, temps
écoulé médian de 2,158 s pour le témoin et 1,464 s compilation comprise
pour le natif. Ce dernier parcours médian compte 1 469 555 pas natifs et
2 266 414 replis. Le temps CPU utilisateur médian monte de 1,181 à 1,272 s.
La dispersion et la charge concurrente empêchent de conclure à un gain
général. Il reste à amortir la recherche par instruction et à élargir le
sous-ensemble compilé. Aucun changement de l’émetteur externe.

Contrôle secondaire du jalon 50 dans `/tmp/j50` — `ref` et `tr` identiques
sur 286 444 lignes, bilans et empreintes concordants. Les fichiers `final`
et `no` sont incomplets et `finalhle` absent au relevé.

## Jalon 52 — branches natives et cache par machine

Le 26 décembre 2026, le natif temporaire accepte les branches, par le
`handler` commun de l'émetteur de m0boy, inchangé : ARM `B`, `BL` et `BX`
(condition autre que NV), Thumb `B`, `Bcc`, les deux moitiés de `BL` et
`BX`. La condition est essayée avant le corps : le chemin non pris rend
zéro sans remplissage, car le gestionnaire commun emploie le même jeton pour
les deux issues. Une branche prise remplit le pipeline même vers
l'instruction suivante, comme `gba_fetched`. `BX` passe par
`armv4t_exchange`, donc le bit T change avant le remplissage, qui lit la
nouvelle largeur. Ces instructions n'ont pas de cycle interne. Une fonction
native rend désormais un entier, non nul quand le bus doit remplir.

Chaque machine garde 256 entrées `(PC, mode, mot)` vers les fonctions
publiées : une boucle de moins de 256 instructions ne passe plus par la
table commune. Les fonctions sont immuables jusqu'à la fermeture du dernier
clone et survivent à une restauration d'état ; le mot est relu à chaque pas.

La fixture `fix_gba_native.gba` appelle en `BL` ARM un stub `BX` vers Thumb,
prend un `BEQ` Thumb vers le demi-mot suivant un tour sur deux, et revient
par un `BX` Thumb : l'adresse de retour ARM survit à un `BL` Thumb. Une
première version de cette fixture laissait Z à zéro et ne prenait jamais le
`BEQ` ; seul le chemin forcé du noyau l'exerçait. Le test compare en plus
une campagne avec et sans natif (rapport, mots RAM, carte), avec fourches IRQ
sur la cartouche et arête conditionnelle forcée sur le multiboot.

Contrôle exhaustif, hors dépôt (`/tmp/j52/emit_check.cpp`, même `Operation`
compilée puis chargée) : 125 392 opérations acceptées par `decode`, dont
62 699 branches — les quinze conditions de `B` et `BL` (NV n'existe pas sur
ARMv4T), `BX` avec chacun des seize registres, les 19 984 demi-mots Thumb
acceptés sur 65 536. Sur 8 025 088 états, registres, CPSR et décision de
remplissage sont identiques à `armv4t_run_arm` et `armv4t_run_thumb`.

Parité sur The Minish Cap (Japan), à un travailleur, rapport, carte et mots
RAM comparés au témoin `DP_GBA_NO_NATIVE=1` :

- HLE, 20 M de pas : identiques, avec 677 fourches, 1 541 fourches IRQ,
  320 fourches résolues, 16 sessions pad et 17 076 sondes d'événement.
  Natif : 9,0 M de pas natifs, 15,7 M de replis, 1,09 M de remplissages,
  14 modules.
- Avec le BIOS : identiques. 640 pas natifs seulement : le code du BIOS
  reste hors du chemin natif.
- Rejeu de 6214M (BizHawk 2.9.1 d'après la base TASVideos,
  `GBA_MGBA_PREFETCH=1 GBA_EEPROM_CYCLES=115000`), 60 M de pas : identiques,
  le témoin étant lui-même reproductible d'une exécution à l'autre.
  2 392 fourches, 1 532 fourches IRQ. Natif : 37,2 M de pas, 55,9 M de
  replis, 4,6 M de remplissages, 67 modules.

À deux travailleurs, deux témoins sans natif diffèrent déjà (rapport, et
parfois carte et mots) : le choix des chemins dépend de l'ordre des
travailleurs. La parité se démontre donc à un travailleur ; à deux, le test
ne compare que mots et carte, sur la fixture.

Coût, trois paires alternées, machine chargée par d'autres sessions
(observations de l'outil, pas des mesures de matériel) :

| Parcours ininterrompu | Témoin | Natif, compilation comprise | Pas natifs | Replis |
|---|---:|---:|---:|---:|
| fixture, 120 trames | 0,820 s, CPU 0,729 s | 0,745 s, CPU 0,803 s | 2,5 M | 1,75 M |
| Minish Cap HLE, 600 trames | 3,866 s, CPU 3,72 s | 4,289 s, CPU 7,76 s | 1,6 M | 14,8 M |

Le rejeu de 6214M avec fourches dure 26,57 s en témoin et 26,61 s en natif.
**Aucun gain à ce jalon.** Trois causes, qui fixent l'ordre des suivants :

1. Seuls l'ALU sans décalage par registre et les branches sont acceptés :
   10 % des pas d'une session ininterrompue de 600 trames, 40 % du rejeu
   avec fourches où chaque chemin rejoue les mêmes boucles. Les accès
   mémoire, les décalages, les registres hauts, `PUSH`/`POP` et les produits
   restent au cœur (jalon 53).
2. La table de 16 384 sites prend une case à la première recherche de tout
   triplet, compilable ou non. Sur une ROM réelle elle sature après
   environ 2 600 sites compilés, et chaque instruction nouvelle paie ensuite
   huit sondes. Elle est signalée, jamais silencieuse (jalon 54).
3. Un pas non compilé paie encore `native_step` (pointeur, ligne d'IRQ,
   lecture, mot, cache) avant `gba_fetched`, et le pas non compilé ne rentre
   jamais dans le cache de la machine : il recherche à chaque exécution.
   Chaque module coûte environ 0,4 s CPU au compilateur.

Les six tests `arm_isa`, `core_gp32`, `core_gba`, `gp32_regs_parity`,
`gba_regs_parity` et `gba_live_native` passent. Aucun changement de
l'émetteur ni du runtime de m0boy.

### Pause après le jalon 52

**Prochain travail demandé** — [une véritable recompilation native, sans
repli](PLAN.fr.md#priorité--une-véritable-recompilation-native) : comme si
les auteurs originaux avaient porté le jeu depuis les sources, un nombre
minimal d'instructions x86 par instruction ARM, et un pas au cœur commun qui
n'est jamais un état stable mais de la couverture découverte et à
recompiler. L'état exact de la reprise est dans le
[plan](PLAN.fr.md#reprise-après-le-jalon-52).

### Jalon 53 en cours — séquences natives et échéances matérielles

Le 26 décembre 2026, reprise des modifications locales de deepeel et des
générateurs de m0boy. La règle du propriétaire est de garder le matériel
hors du calcul émis. Le processeur peut enchaîner des instructions tant
qu'aucun événement ni point de fourche ne peut intervenir.

Sur GBA, `gba_rom_run` réserve une séquence ARM ou Thumb sans accès aux
données ni cycle interne. Elle compte la première lecture et les suivantes
selon WAITCNT, ou avance la prélecture lorsque la file est vide et la
lecture en vol. L'émetteur coupe aux limites de rafale de 128 Kio et aux
changements de région. À l'échéance exacte, la réservation échoue sans
modifier le bus. Le pas précis laisse le runtime servir les événements.
En RAM, deepeel vérifie les octets du bloc, borne le coût avant l'entrée et
rend la main avant une écriture dans le code ou un accès hors RAM.

Sous Linux, les modules temporaires de deepeel appellent les fonctions
`gba_*` exportées par l'hôte. Une même table publie les pas et les blocs
du module, y compris les séquences après un accès isolé. Le noyau observe
d'abord la séquence, puis comptabilise ses instructions internes. Une
source d'IRQ nouvellement disponible impose une nouvelle observation.
`DP_GBA_SINGLE_STEP=1` désactive les blocs pour comparaison et
`DP_GBA_NO_NATIVE=1` conserve le cœur commun seul. Le compteur `core`
inclut la découverte initiale pendant la compilation.

Sur GP32, les boucles locales qui ne touchent qu'aux registres et reviennent
au début de la séquence restent dans le C généré. La vérification de la
ligne de cache a lieu à l'entrée. Chaque tour dépense ses pas et ses cycles
dans le budget de l'ordonnanceur. La fin du budget, la condition de sortie
ou une instruction qui peut agir sur le bus terminent ce chemin.

#### Mesures sur hôte Linux

Les compteurs `perf stat -e instructions:u` couvrent aussi les périphériques
pendant le rejeu. La génération et la compilation AOT sont exclues.

| Parcours | Pas invités | Instructions x86 | x86 par pas | Replis |
|---|---:|---:|---:|---:|
| GP32, Pinball Dreams, reprise 1600 à 2450 | 1 134 007 440 | 65 948 741 168 | 58,16 | 0 |
| GBA, Super Mario Advance 2, 300 trames | 22 670 535 | 1 985 188 496 | 87,57 | 0 |

Le profileur GP32 retrouve les 850 frontières VBlank, les 26 870 exceptions,
les registres, le CPSR, la SDRAM et les pixels du témoin. Il compte zéro
appel générique. Sur GBA la trace, l'état, les images et le son concordent.
La même construction Clang `-O2` du témoin m0boy `96d8e68` coûte 87,60 x86
par pas. Le gain global sur ce parcours GBA est négligeable.

Pour isoler le calcul, le module ROM de `gba_native_check 0 3000` contient
16 fois `ADD r0,r0,#1`. Le désassemblage du bloc montre une seule addition
de 16 à R0. Deux millions d'appels directs au bloc, rafale séquentielle,
prélecture désactivée et échéance au-delà de la mesure, coûtent 118 236 157
instructions x86 contre 1 748 236 908 en appelant les 16 pas compilés
séparément. Les deux finissent à R0 = 32 000 000 et 192 000 000 cycles.
Ce microtest exclut la recherche de bloc, l'exploration et la compilation.

Les jalons 53 et 54 restent ouverts. Les séquences interrompues, la
découverte à froid et les instructions isolées ont encore un coût. Les
mesures AOT ne donnent pas le coût total de l'exploration en direct.

Le dépôt m0boy associé est au commit `85e4396`. Les cinq tests C du
runtime GBA passent. Dans deepeel, `build/tests/gba_native_check 25 3000`
compare les deux machines après chaque retour au noyau sur 25 programmes
aléatoires et trois boucles déterministes. Résultat de cette exécution,
25 459 retours comparés et 4 527 blocs, sans divergence. Les tests
`core_gba` et `gba_live_native` couvrent aussi les sondes du clavier,
les fourches d'IRQ, la réécriture en EWRAM et les reprises.

#### Attentes invariantes et lecture groupée du LCD (m0boy `e0bee7c`)

Le compilateur suit les registres lus avant leur première écriture dans
une boucle de scrutation. Si aucun de ces registres ne change, que les
calculs ne dépendent pas des drapeaux entrants et que les quatre drapeaux
sont redéfinis, un seul tour pris fournit l'état des tours identiques.
Le test `arm_poll` couvre notamment les accumulateurs, ADC, RRX et les
instructions conditionnelles.

Sur GBA, le code Thumb compte les tours complets qui finissent strictement
avant le prochain événement. Sur GP32, le dernier échantillon doit être lu
avant le changement du compteur LCD. Le budget matériel et le nombre de pas
restants bornent le saut. Le dernier pas reste disponible pour la sortie
précise du cœur. Le rendu GP32 lit aussi les lignes SDRAM de 8 ou 16 bits
en une copie lorsque les lectures ne sont pas observées.

Même protocole et mêmes parcours que ci-dessus, périphériques compris.

| Parcours | Instructions x86 | x86 par pas avant | x86 par pas après | Baisse |
|---|---:|---:|---:|---:|
| Pinball Dreams, GP32 | 52 561 903 100 | 58,16 | 46,35 | 20,3 % |
| Super Mario Advance 2, GBA | 1 894 513 123 | 87,57 | 83,57 | 4,6 % |

Sur GP32, le saut seul coûte 57 851 170 732 instructions sur ce parcours.
Les 850 frontières VBlank, les registres, le CPSR, la SDRAM et les pixels
concordent avec le témoin. Sur GBA la trace de 300 trames, l'état, les
images et le son concordent. Aucun repli sur ces deux parcours AOT.
Ces observations sur hôte Linux ne mesurent ni un port natif de référence
ni l'exploration à froid.

#### Double scrutation et préchargement de la cartouche (m0boy `0a3b054`)

Sur GP32, le générateur reconnaît deux groupes successifs de trois
instructions ARM (chargement, comparaison, branchement conditionnel).
Il vérifie les mots des deux lignes de code si la boucle en chevauche
deux. Si la première branche continue et la seconde revient au début,
le nombre de tours complets est borné par la durée de stabilité des
deux lectures, le prochain événement et le budget de pas. La lecture
d'une ligne déjà présente dans le cache de données respecte son contenu,
y compris les écritures que la SDRAM ne voit pas encore.

L'index des traductions de données mélange les bits de section et de page
pour éviter que le compteur LCD et une variable en RAM de même décalage
s'évincent à chaque tour. Les écritures successives dans une ligne absente
réutilisent le résultat de la recherche parmi les 64 voies. Le remplissage
de cette ligne et la restauration d'un état annulent cette information.

Sur GBA, la réservation d'une séquence de calcul inclut la lecture de
l'instruction suivante, même si celle-ci accède à la mémoire ou branche.
Le générateur conserve son exécution à la date prévue. Le calcul du délai
tient compte des demi-mots en attente et du redémarrage du préchargement.
En cas de saturation ou d'avance résiduelle de la file, le cœur conserve
les lectures individuelles. Le rendu collecte les priorités possibles
pendant le parcours des sprites et évite les effets sans cible.

Même protocole AOT que précédemment, périphériques compris, sur Linux x86.
Les pourcentages comparent les compteurs d'instructions hôte à ceux du
commit `e0bee7c`.

| Parcours | Instructions x86 | x86 par pas avant | x86 par pas après | Baisse |
|---|---:|---:|---:|---:|
| Pinball Dreams, GP32 | 40 016 059 054 | 46,35 | 35,29 | 23,9 % |
| Super Mario Advance 2, GBA | 1 366 804 323 | 83,57 | 60,29 | 27,9 % |

Les deux parcours restent entièrement recompilés. Les 850 VBlank GP32,
les registres, le CPSR, les pixels et la SDRAM concordent. La trace GBA
de 300 trames, l'état final, les images et le son concordent aussi.
Sur GBA, avant les changements du rendu, le compteur valait
1 699 914 138 instructions x86. Le gain total inclut donc une part
importante de travail vidéo évité. Ces chiffres ne permettent pas de
conclure à la parité avec un port natif.

## Jalon 54 — campagne et attentes ARM

Le 27 décembre 2026, reprise sur `memscan/master` et `m0boy/main`.
La campagne dans `src/explore/auto.c` autorise désormais les deux machines
à publier `start.state` avec `--snap-first`. Les essais aléatoires sans
instantané propre le chargent avec `--from-state`. Le départ depuis la mise
sous tension reste possible en l’absence de fichier après le délai d’attente.
Les magasins de pages restent privés. Les deux fonctions `state_write`
joignent au fichier les pages que `state_read` réindexe dans le processus
lecteur. Les tests `core_gp32` et `core_gba` passent dans des processus
distincts avec des magasins distincts. Ils vérifient le format de reprise.
La sélection des tâches de campagne reste à mesurer sur un parcours complet.

### Étape 1 du portage — relever les attentes et tester leur échéance

Dans m0boy, `recompiler/src/cpu/armv4t/regions.h` produit le relevé
`ARM_WAIT` dans le fichier C principal de chaque projet. Extraire les
lignes avec `grep ARM_WAIT aot/*.c`. Chaque ligne donne le mode, le PC du
branchement, sa cible et la classe. Les appels BL sont exclus. Une branche
directe vers une adresse antérieure ou elle-même peut être un calcul, une
attente, un saut vers une autre fonction ou un piège. Le relevé est statique.
Il ne mesure ni les passages ni le temps gagné.

| Classe | Traitement |
|---|---|
| `stable` | La valeur lue et les entrées de la condition permettent de sauter des tours complets. |
| `paired` | Deux lectures GP32 ont une fenêtre de stabilité commune et les deux tests autorisent un nouveau tour. |
| `iterated` | Le corps est traduit mais une dépendance impose de rejouer chaque tour. |
| `unclassified` | Branche arrière sans traitement d’attente spécialisé. |

Dans les projets exportés, compiler le C sans définition additionnelle
pour l’oracle fidèle. Pour la variante expérimentale, utiliser un second
répertoire de compilation avec `-DCMAKE_C_FLAGS=-DM0_ARM_EVENT_WAIT`.
Ce réglage concerne les attentes reconnues dans le C généré. Les autres
instructions conservent leurs coûts. L’interpréteur commun reste le secours
des entrées inconnues. Le compteur de pas de la variante représente les
tours matérialisés, donc son dénominateur change. Comparer les coûts par
trame et les sorties observables.

- `recompiler/src/system/gba_aot.cpp` reconnaît les lectures LDRH Thumb
  en ROM. Les gardes de `gba_poll_cost` vérifient notamment le préchargement,
  les IRQ, l’alignement et le port (IWRAM, DISPSTAT ou VCOUNT). Le premier
  essai qui allait directement à `next - 1` décalait la phase de lecture.
  Sur 300 trames il gardait les images mais changeait le son et l’état.
  Le calcul final retranche le reste modulo le coût du tour. La dernière
  itération qui franchit l’événement suit le chemin ordinaire.
- `recompiler/src/system/gp32_aot.cpp` traite les LDR ARM simples et doubles
  sur code vérifié. Le saut est borné par la durée de stabilité et le budget
  du S3C2400. Dans `gp32_aot_templates.inc`, sans MMU les lectures directes
  de SDRAM ne peuplent pas `read_pages`. Elles peuvent lire la RAM sous les
  mêmes gardes que le bus direct. Le test d’une boucle sur un mot nul a
  permis d’identifier ce cas. Le rappel de stabilité reste obligatoire.

### Reproduire les essais

Depuis memscan, puis depuis m0boy après le changement de répertoire :

```sh
cmake --build build -j6 --target deepeel test_arm_poll
ctest --test-dir build -R 'core_gba|core_gp32|arm_poll|arm_isa|gba_native_check|gba_live_native' --output-on-failure
cd ../m0boy
cmake --build build --target m0recomp -j4
python3 tests/test_gp32_native.py build/bin/m0recomp .
python3 tests/test_gba_native.py build/bin/m0recomp
```

Les six tests deepeel passent. Les tests de projets génèrent leurs fixtures.
La GBA exécute une attente VCOUNT puis une boucle sans accès matériel.
La GP32 contrôle le budget et les pas restants, avec et sans l’option.

### Parcours de référence sur cet hôte

Les fichiers de travail suivants sont temporaires. Ne pas les versionner.
Les cartes se reconstruisent avec les parcours du jalon 53 si elles ont
disparu. Les nombres ci-dessous concernent cette couverture.

| Parcours | Stables | Doubles | Itérées | Non classées |
|---|---:|---:|---:|---:|
| Super Mario Advance 2, 300 trames | 1 | 0 | 0 | 84 |
| Pinball Dreams, trames 1600 à 2450 | 2 | 1 | 0 | 367 |

GBA — branche `08000534 → 0800052e`. La carte `/tmp/gba46/map` est passée à
`gba_recompile` avec la cartouche hors dépôt. Les trois parties de C et le
fichier principal se compilent avec `-DM0_GBA_AOT` et les sources
`gba_{boot,bus,ppu,audio,save,bios,run,code}.c` du runtime. Lancer
`--frames 300 --trace FICHIER`. Comparer au témoin `/tmp/gba46/ref`, y
compris horloge, PC, CPSR, images, son et IWRAM. Exclure seulement le
deuxième champ (pas) pour la variante. La trace fidèle concorde octet par
octet, avec 22 670 535 pas et aucun repli.

GP32 — branches simples `0c22bdd8 → 0c22bdc4` et `0c22c038 → 0c22c024`,
double `0c7b154c → 0c7b1538`. Dans un répertoire neuf, reprendre
`trace.code` et `image.bin` de `/tmp/arm53-prof/reference`. Exécuter
la cible `emit` de `tools/gp32_profile` depuis ce répertoire. Configurer
deux builds de ce même outil avec Clang, Release, `-DM0_GP32_LTO=OFF`
et `-DM0_GP32_AOT=/chemin/absolu/app.c`. Compiler la cible `replay`.
Depuis chaque build, lancer sous Bash :

```sh
./replay /tmp/tmp.gb7M8nTwIu/{bios,card,build/state1600} /tmp/gp39/inputs 2450
for f in regs cpsr pixels sdram vblanks; do cmp "$f" "/tmp/arm53-prof/reference/$f"; done
```

### Résultats du 27 décembre

Le changement des émetteurs et les tests sont dans m0boy `2fb2a400`.
Les deux scripts Python de projets natifs passent. Sur la fixture GBA
générale, les 400 trames fidèles donnent 202 895 pas, sans repli. La
fixture VCOUNT vérifie les sorties des deux modes sur deux trames et
exige une baisse du nombre de pas matérialisés. La fixture GP32 contrôle
le budget dans les deux modes, puis compare le projet fidèle à l’interpréteur.

Sur Super Mario Advance 2, la variante corrigée matérialise 9 939 575 pas
en 300 trames, sans repli. Les 300 lignes de trace concordent après retrait
du compteur de pas. Les trois empreintes finales sont identiques
(`76b4d337a2fb7d72` pour l’état incluant la sauvegarde, `1edd65ff7475f9c3`
pour les images et `dba1f1d31eefbe7f` pour le son). Les niveaux de compilation
diffèrent entre ces contrôles fonctionnels. Aucun gain de vitesse ne peut
être déduit de ces compteurs. Fichiers locaux de cette étape :
`/tmp/arm54/faithful.trace` et `/tmp/arm54/gba-final/trace`.

GP32 — la carte de référence comporte 12 176 instructions ARM, réparties
en cinq parties. Le mode fidèle retrouve les cinq fichiers témoins à
l’identique, avec 1 134 007 440 pas et 26 870 exceptions. La première
variante événementielle conservait les pixels mais décalait le PC dès
la trame 1601. Sur 850 frontières, 674 présentaient un écart hors compteur
de pas. La SDRAM finale différait aussi.

Le correctif m0boy `ca05a820` arrondit la fenêtre au dernier tour complet.
Sur une attente simple, le dernier chargement doit rester strictement
avant la limite de stabilité. Sur une double, les deux lectures doivent
tenir dans la fenêtre commune. Les deux modes du test `gp32_aot_exits.c`
ont été recompilés et rejoués avec l’émetteur corrigé. Les deux parties
modifiées du parcours ont été recompilées, les autres vérifiées identiques.
La variante corrigée matérialise 219 772 962 pas, avec 26 870 exceptions
et aucun repli. Les registres, le CPSR, les pixels et la SDRAM finale
sont identiques. Les 850 enregistrements VBlank concordent pour les cycles,
les exceptions, le CPSR et les 16 registres. Pour vérifier ce dernier point,
chaque ligne binaire contient 20 entiers de 64 bits. Ignorer uniquement
le premier, le cumul des pas. Comparer `/tmp/arm54/corrected/vblanks`
à `/tmp/arm54/gp-faithful/vblanks`. Le dossier `gp-event` garde l’essai
initial divergent. Ce parcours ne contrôle pas le son ni la sauvegarde
GP32. Les fichiers de sortie ne donnent pas une empreinte vidéo à chaque
trame. Le prochain essai devra ajouter ces observations avant de conclure
à une équivalence plus large.

**Arrêt à la fin de l’étape 1.** Reprendre à l’étape 2 du [plan](PLAN.fr.md).
Les émetteurs ont été testés directement après la dernière correction.
Reconstruire `m0recomp` et les projets exportés avant toute nouvelle mesure.

## Jalon 55 — lectures et attentes observées

Le 27 décembre 2026, étape 2, m0boy `ca05a820`. Aucune extension du
domaine accéléré. Les chiffres ci-dessous décrivent les deux parcours du
jalon 54 sur hôte. Les mesures de fréquence viennent de l’interpréteur.
Les sondes AOT mesurent séparément les passages dans les gardes des
attentes et les avances effectives de l’horloge.

### Reproduire les observations

Depuis memscan, configurer `tools/gp32_profile` en Release sans LTO dans
un dossier externe neuf. Les commandes suivantes supposent des chemins
absolus pour les outils, les données et le répertoire de travail. Ce parcours archivé utilisait
yAnl pour le démarrage, la carte `direct.smc` du jalon 30 et les masques
du jalon 39. La queue de l’image du témoin à 1600 contient le BIOS
1.57E (SHA-256 `3655a675d3d3ccc7a132b4c2cc1a2cc38d3f880d85ffa75b1747316abb8b61cc`).
Le démarrage direct avec ce BIOS et les mêmes entrées ne charge pas
Pinball Dreams. Garder deux chemins distincts pour le nouveau parcours décrit ci-dessous.
La fonction `inputs(Path(...))` de `targets/gp32/runtime/bundle.py` convertit
`pinball-yanl.txt` en masques, à compléter de zéros jusqu’à 4 900 octets.

```sh
P=$PWD/tools/gp32_profile
M=$(realpath ../m0boy)
cmake -S "$P" -B "$D/build" -DCMAKE_BUILD_TYPE=Release -DM0_GP32_LTO=OFF
cmake --build "$D/build" --target replay emit -j2
python3 "$P/test_waits.py" "$D/build/emit" "$M/targets/gp32/runtime"
python3 "$P/test_gba_waits.py" "$M/build/bin/m0recomp"
python3 "$M/tests/test_gba_native.py" "$M/build/bin/m0recomp"
cd "$D"
build/replay "$YANL" "$CARTE" --checkpoint "$MASQUES" 1600
GP32_PROFILE_LOOPS=1 build/replay "$FW157E" "$CARTE" checkpoint.state "$MASQUES" 2450
build/emit
python3 "$P/loops.py" app.c sites.tsv > branches.txt
python3 "$P/waits.py" . probes
```

Compiler les deux projets comme au jalon 54, avec `app.c` en mode fidèle
et `probes/app.c` avec `-DM0_ARM_EVENT_WAIT`. Lancer chaque rejeu dans
son répertoire avec `GP32_VERIFY_MEDIA=1`, `$FW157E` et le même `checkpoint.state`.
Vérifier avec `python3 -B "$P/compare_waits.py" ref event 2450`.
Le profil de mesures de performances habituel reste sans ces sondes.

Pour la GBA, depuis `$M/targets/gba/runtime`, utiliser le même compilateur
pour tous les fichiers avec `GBA_TRACE`. La sonde observe les échanges
de données du CPU, hors DMA. Revenir dans un dossier de travail distinct
pour générer les sources. Exemple sous Bash avec la cartouche du jalon 54.

```sh
clang -DGBA_TRACE -O2 -I. gba_{boot,bus,ppu,audio,save,bios,run,code}.c \
  "$P/gba_sites.c" -Wl,--wrap=gba_step -o "$G/interp"
cd "$G"
./interp "$ROM" --frames 300 --trace trace --code map
"$M/build/bin/m0recomp" "$ROM" --target desktop -o generated --coverage map
python3 "$P/loops.py" generated/aot/game.c sites.tsv > branches.txt
python3 "$P/waits.py" generated/aot probes
```

Compiler les `probes/game*.c` avec les huit sources du runtime et
`-DM0_GBA_AOT -DM0_ARM_EVENT_WAIT`. Comparer les traces en omettant
uniquement le deuxième champ, le compteur de pas.

### Interprétation et contrôles

`loops.py` relie chaque branche directe au compteur des transferts arrière
du même PC et du même mode. Les lectures et écritures sont celles des
instructions observées dans l’intervalle entre cible et branche. Les
chemins alternatifs peuvent s’y mêler. Un `+` après la dernière adresse
signale plusieurs adresses pour une même instruction. Une adresse fixe
ne prouve ni l’invariance de la valeur ni l’absence d’effet de bord.
Les boucles sans accès observé demandent une analyse des registres vivants
pour distinguer calcul et délai.

| Branche | Adresses | Consultations | Fenêtre indisponible | Avances | Autres passages sans avance |
|---|---|---:|---:|---:|---:|
| GP32 0c22bdd8 | 14a00000 | 1 033 995 | 957 | 515 533 | 517 505 |
| GP32 0c22c038 | 14a00000 | 21 947 | 555 | 10 271 | 11 121 |
| GP32 0c7b154c | 0c7b0398 et 14a00000 | 20 293 | 20 | 19 922 | 351 |
| GBA 08000534 | 03002b64 | 116 105 | 889 | 105 087 | 10 129 |

Les quatre sites ont effectivement avancé l’horloge. Les adresses des
sondes sont restées fixes. La dernière colonne regroupe condition de
sortie et marge insuffisante pour sauter un tour. Elle exclut les
consultations dont la durée de stabilité ou le coût vaut zéro. Ces
passages continuent en code généré. Aucun repli interprété sur les deux
parcours AOT, donc zéro pour code changé, absence de couverture ou réveil
sur GP32. La fixture impose au contraire un repli pour chaque première
instruction modifiée en SDRAM.

GP32 — 850 VBlank identiques hors pas, 26 870 exceptions dans les deux
modes, 1 134 007 440 et 219 772 962 pas. Les empreintes FNV-1a 64 bits
par trame concordent pour les pixels, le son stéréo avec sa fréquence
(369 143 couples au total) et l’EEPROM. Registres, CPSR, SDRAM, pixels
et EEPROM finaux identiques octet pour octet. Même empreinte finale de
la carte. L’EEPROM est restée constante, la carte en lecture seule et
son indicateur de modification nul. Ce parcours ne valide donc pas
l’écriture persistante. Un quota de disque a interrompu deux compilations.
Les objets réutilisés du jalon 54 ont été contrôlés par identité des
sources ou de leur prétraitement fidèle. Les parties 001 et 004 avec
sondes et le fichier principal instrumenté ont été recompilés. Les sorties
`output/wait55/{ref,event}` ont survécu au redémarrage, contrairement
aux fichiers temporaires de départ.

GBA — 300 trames, 22 670 535 pas fidèles et 9 939 575 pas événementiels.
Même état, images et son qu’au jalon 54. Sur 85 branches, 11 sans retour
observé, 45 avec écritures, 20 à lectures variables, 7 sans transfert de
données observé, une attente accélérée (3 403 749 retours) et une autre
à adresses fixes. Cette dernière, `0809e378`, compte 658 560 retours et
lit `030022f4` et `0d000000`. Conserver les lectures du port EEPROM,
car `gba_eeprom_read` peut consommer un bit ou mettre à jour l’état occupé.
Les quatre boucles ARM actives en IWRAM comportent des écritures, dont
`030016e8` avec 51 833 retours. La cinquième branche ARM est inactive.

Les tests GP32 exercent la lecture simple, la double à cheval sur deux
lignes de cache, la lecture Thumb, le délai par décrément et la somme
accumulée. Après 119 cycles et l’instruction finale comptée par l’appelant,
une IRQ doit retrouver le bon PC de retour. La fixture GBA observe la
même attente ARM de VCOUNT en ROM puis en IWRAM, suivie d’une boucle sans
événement. Les trois branches restent fidèles dans les deux modes.
Le test natif m0boy valide aussi VCOUNT Thumb et la réécriture en RAM
par IRQ sur 400 trames (202 895 pas, aucun repli sur le test général).

### Reprise après redémarrage

Le point de reprise d’origine a disparu avec `/tmp`. La reconstruction
depuis yAnl avec `--checkpoint` donne un **deuxième parcours**. À 1600,
42 octets de SDRAM diffèrent de l’image initiale conservée. Le premier
VBlank comparé est à 1 853 062 829 cycles au lieu de 1 853 062 828.
La cause de cet écart entre les deux départs reste indéterminée.
Ne pas remplacer le premier témoin par le second.

Sur ce nouveau départ, les deux exécutables AOT conservés retrouvent
entre eux les 850 frontières et les empreintes des 369 152 couples
stéréo. Les contrôles finaux passent également. Les compteurs donnent
1 134 036 000 pas fidèles et 219 801 564 événementiels, 26 872 exceptions
et aucun repli interprété dans les deux cas. Les deux attentes simples
ont les mêmes compteurs que dans le tableau. La double donne 20 294
consultations, 22 indisponibilités et 19 922 avances.

Les deux fixtures du profil sont aussi enregistrées dans CTest en
configurant avec `-DM0RECOMP=/chemin/absolu/vers/m0recomp`. Résultat
de `ctest --test-dir /tmp/w55-tests --output-on-failure` sur cet hôte,
2/2. Les essais négatifs sur copies temporaires, un cycle modifié puis
une empreinte d’image modifiée, sont rejetés à la trame 1601.

<a id="jalon-56"></a>
## Jalon 56 — démarrage direct GP32

Le premier argument de `replay` et de `profile_gp32.py` est le jeu.
Le deuxième est `-` sans carte ou le chemin d’une carte de données
en lecture seule. Le HLE démarre l’application directement. L’image AOT
contient uniquement les 8 Mio de SDRAM. L’identité de l’état dépend de la
SDRAM initiale et exclut la valeur 1 des anciens états.

Depuis memscan, avec le chemin absolu du FXE dans `JEU` et un dossier neuf
dans `D`, reproduire le contrôle court sans bouton avec les commandes suivantes.

```sh
P=$PWD/tools/gp32_profile
cmake -S "$P" -B "$D/build" -DCMAKE_BUILD_TYPE=Release -DM0_GP32_LTO=OFF
cmake --build "$D/build" --target replay emit -j6
ctest --test-dir "$D/build" --output-on-failure
cd "$D"
truncate -s 60 inputs
build/replay "$JEU" - --checkpoint inputs 10
build/replay "$JEU" - checkpoint.state inputs 30
build/emit
cmake -S "$P" -B native -DM0_GP32_AOT="$PWD/app.c" -DCMAKE_BUILD_TYPE=Release -DM0_GP32_LTO=OFF
cmake --build native --target replay -j6
cd native
./replay "$JEU" - ../checkpoint.state ../inputs 30
for f in regs cpsr pixels sdram vblanks; do cmp "$f" "../$f" || exit 1; done
```

Pinball Dreams sur cet hôte, trames 11 à 30 comprises, donne 178 sites ARM,
26 683 200 pas et zéro repli. Les cinq fichiers concordent. Un état dont
l’identité a été ramenée à 1 est refusé (code 2). CTest valide
`gp32_direct` et `gp32_waits` (2/2). Le premier génère un GXB et vérifie
aussi le refus de son état après modification du programme.

Le test couvre le démarrage. Avant de mesurer l’horloge du portage,
établir un parcours jouable avec les entrées comptées depuis le FXE.
Les trames des anciens scripts incluaient la navigation du lanceur.

<a id="jalon-57"></a>
## Jalon 57 — décompte groupé des cycles GP32 et GBA en mode fidèle

Le changement de m0boy `344d176d` et les tests de deepeel `ffb0190e`
relèvent du [modèle fidèle](../../RECOMPILATION-MODELE-SATURN.fr.md).
Dans `gp32_aot.cpp`, le C généré débite encore `extra * lap_cost` ou
`laps * cost` du budget. Dans `gba_aot.cpp`, il avance `g->now` de
`cost * trips`. Le nombre de tours détermine toujours le temps écoulé.
La suppression du comptage demandée à l’étape 2 du
[portage](../../RECOMPILATION-PORTAGE.fr.md) correspond à l’étape 3
du [plan ARM](PLAN.fr.md). Elle reste à implémenter.

Dans m0boy, configurer la cible AOT avec `-DM0_ARM_PORT_CLOCK=ON`
ou passer `--port-clock` à `profile_gp32.py`. Régénérer le C avec le
nouvel émetteur. Le mode fidèle reste actif par défaut.

Après le contrôle du code et du premier tour par `run_ready`, une boucle
ARM ou Thumb sur registres qui revient à son début dans la même ligne
calcule son plafond de tours à partir des pas restants et de l’échéance
du SoC. Elle exécute chaque opération et impute les tours supplémentaires
en une fois à la sortie, même si la branche cesse d’être prise avant
l’échéance. Le dernier pas reste à la charge de l’appelant. Les boucles
de délai gardent leur durée. Les accès mémoire restent hors de ce chemin.

Dans le dossier de construction du jalon 56, avec `M0RECOMP` configuré,
`ctest --test-dir "$D/build" --output-on-failure` valide les trois tests
GP32 et GBA. La fixture GP32 compare 1 024 combinaisons de compteurs,
coûts et limites de pas avec et sans l’option, puis refait la comparaison
avec les attentes événementielles. Une boucle Thumb inconditionnelle rend
la main au bout de 120 cycles et accepte l’IRQ.

Rejeu HLE de Pinball Dreams avec 4 900 octets nuls, état à 300,
fin à 303, mêmes commandes qu’au jalon 56 avec l’option activée.
Les cinq fichiers concordent sur 4 002 480 pas, sans repli. Aucun site
de ce court extrait ne déclenche la nouvelle spécialisation. La validation
de celle-ci repose sur les fixtures. Aucun gain de performance mesuré.
La synchronisation vidéo et les lectures temporelles restent à traiter.

### Attentes itérées et comparaison des médias

La même option CMake s’applique aux projets PC GBA régénérés. Pour les
attentes avec dépendance entre tours, le code ARM GP32 borne le groupe
par la durée de stabilité de la lecture, les cycles et les pas disponibles.
Le code Thumb GBA ne regroupe que les tours pris strictement avant la
prochaine échéance. Le tour qui franchit cette échéance reste fidèle.
Les tests GP32 rejouent les 1 024 combinaisons supplémentaires sur une
lecture suivie d’un décompte. La fixture GBA ajoute une lecture Thumb de
VCOUNT avec préchargement et compteur.

Avec `--verify-media`, `profile_gp32.py` compare le cœur, le natif et la
version instrumentée pour chaque trame (image, son, EEPROM et indicateur
de modification de la carte). La comparaison finale inclut l’EEPROM et
l’empreinte de la carte si elle existe. Le hachage entre dans la mesure
du coût hôte. Désactiver cette option pour mesurer les performances.

Sur les deux rejeux directs à 300 décrits ci-dessus, relancés avec
`GP32_VERIFY_MEDIA=1`, la commande
`python3 -B tools/gp32_profile/compare_waits.py "$REF" "$NATIF" 303`
valide trois trames et 1 303 couples stéréo sans carte. Le test
`gp32_direct` vérifie le rejet d’une empreinte audio modifiée.

<a id="jalon-58"></a>
## Jalon 58 — attente native GP32 sur lecture ARM invariante

Le générateur et le runtime GP32 de m0boy doivent être reconstruits ensemble.
Avec `M0_GP32_NATIVE_WAIT=ON` (désactivé par défaut), le bloc `stable`
vérifie les mots de code et la validité de la lecture, puis évalue un tour.
Si la branche est prise, il rend le PC de tête et la durée de stabilité
à la machine. Celle-ci avance jusqu’au premier événement ou changement
possible de la lecture. Le bloc ne débite aucun cycle. Le retour sans
attente garde le coût final ordinaire du répartiteur. Les lectures non
validées et les budgets de pas insuffisants gardent le chemin fidèle.
Les décomptes logiciels et les doubles lectures ne sont pas portés.

La première version rendait `span` tel quel après un tour puis reprenait au
PC de tête. La machine avançait donc d’un nombre de cycles qui n’était pas un
multiple de la boucle : la phase du programme dérivait de `span` modulo la
longueur de la boucle, et un événement qui tombait pendant l’attente voyait
le PC de tête au lieu de l’instruction courante. C’est la cause du VBlank 601
(0c22be8c contre 0c22be94) et des deux octets de SDRAM divergents dans la pile
d’IRQ (adresse de retour 0c22be00 contre 0c22bdfc). Le générateur ne saute
plus que des tours complets qui tiennent avant le prochain événement ; une
stabilité finie est arrondie au tour supérieur, la branche non prise repasse
par le chemin ordinaire et l’instruction au-delà de l’événement garde son
coût par le répartiteur.

Depuis memscan, avec un dossier neuf D et le chemin absolu J du FXE de
Pinball Dreams, START et A sont maintenus 12 trames sur 50 depuis le départ.
La copie instrumentée utilise aussi la macro demandée par waits.py.

```sh
P=$PWD/tools/gp32_profile
cd "$D"
cmake -S "$P" -B build -DCMAKE_BUILD_TYPE=Release -DM0_GP32_LTO=OFF
cmake --build build --target replay emit -j2
ctest --test-dir build --output-on-failure
python3 -c 'import struct;open("inputs","wb").write(b"".join(struct.pack("<H",320 if i%50<12 else 0) for i in range(1600)))'
build/replay "$J" - --checkpoint inputs 600
export GP32_VERIFY_MEDIA=1
build/replay "$J" - checkpoint.state inputs 606
build/emit
python3 "$P/waits.py" . probe
cmake -S "$P" -B native -DM0_GP32_AOT="$PWD/probe/app.c" -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_FLAGS_RELEASE="-O0 -DM0_ARM_EVENT_WAIT" -DM0_GP32_LTO=OFF -DM0_GP32_NATIVE_WAIT=ON
cmake --build native --target replay -j2
(cd native && ./replay "$J" - ../checkpoint.state ../inputs 606)
for f in media.tsv pixels eeprom; do cmp "$f" "native/$f" || exit 1; done
python3 -B "$P/compare_waits.py" . native 606
```

Deux tests sur deux réussis. La fixture contrôle aussi le C émis, la sortie
après changement de valeur, l’IRQ, la réécriture du code en RAM, l’arrondi
d’une lecture finie (stabilité 5 pour une boucle de 3 cycles : 6 cycles),
l’arrêt exact avant un événement (budget 1 : chemin ordinaire, PC après
l’instruction) et une boucle stable à cheval sur deux lignes de cache. Sur
cet hôte, 1 034 sites ARM, dont quatre boucles stables, lisent 14a00000 :
0c22bdd8 (6 061 consultations, 4 013 attentes), 0c22be04 (150, 97),
0c22c038 (108, 73) et 0c22cb90 (40, 1 lecture indisponible, 24 attentes).
Le rejeu passe de 8 004 960 à 1 031 520 pas, sans repli. Les six trames 601
à 606, les images, 2 605 couples stéréo et l’EEPROM concordent, sans carte ;
la comparaison des VBlank passe au VBlank 601 (R15 0c22be8c des deux côtés)
et la SDRAM finale est identique. Le rejeu natif sans sondes (Clang -O1)
donne les mêmes sorties que celui avec sondes. Aucune mesure de vitesse.

Cet extrait exerce les attentes LCD ; le parcours jouable du jalon 59 et
les fixtures couvrent la suite immédiate. Les doubles lectures natives,
les autres lectures temporelles, la synchronisation VBlank/HBlank par défaut
et la GBA restent à traiter.

<a id="jalon-59"></a>
## Jalon 59 — parcours direct GP32 jusqu’à la table

Le [script direct](pinball-hle.txt) part du démarrage HLE sans firmware ni
carte. Il reprend les entrées du [script yAnl](pinball-yanl.txt) avant la
trame 1800, retire les impulsions START+A de 1800 à 2000, ajoute A maintenu
de 1801 à 1805 puis de 1830 à 1835 pour valider New Game et la table
« IGNITION », et garde BAS de 2010 à 2149 pour lancer la bille. Les captures
toutes les 100 trames montrent les crédits (100–400), le logo Logik State
(500–700), l’écran titre (800–1000), le menu (1100–1800), le choix de table
(1850), le plateau (1900–2100) puis « launch again » (2200). Le script fait
2 151 trames ; les masques sont complétés par des zéros jusqu’à la trame
2200.

Pour rejouer le parcours depuis l’état 1800 (mêmes entrées avant 1800 que
le jalon 58), avec les mêmes variables `D` et `J` qu’au jalon 58, et comparer
le portage natif :

```sh
P=$PWD/tools/gp32_profile
M=$(realpath ../m0boy)
S=$(realpath docs/platform/gp32/pinball-hle.txt)
cd "$D"
python3 - "$S" "$M" <<'PY'
import sys
from pathlib import Path
sys.path.insert(0, str(Path(sys.argv[2]) / "targets/gp32/runtime"))
from bundle import inputs
data = inputs(Path(sys.argv[1]))
open("inputs", "wb").write(data + bytes(2 * 2200 - len(data)))
PY
cmake -S "$P" -B build -DCMAKE_BUILD_TYPE=Release -DM0_GP32_LTO=OFF
cmake --build build --target replay emit -j2
build/replay "$J" - --checkpoint inputs 1800
mkdir ref && cp checkpoint.state ref/ && cp inputs ref/
export GP32_VERIFY_MEDIA=1
(cd ref && ../build/replay "$J" - checkpoint.state inputs 2200)
(cd ref && ../build/emit && python3 "$P/waits.py" . probe) || exit 1
cmake -S "$P" -B ref/native -DM0_GP32_AOT="$PWD/ref/probe/app.c" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_FLAGS_RELEASE="-O0 -DM0_ARM_EVENT_WAIT" -DM0_GP32_LTO=OFF \
  -DM0_GP32_NATIVE_WAIT=ON
cmake --build ref/native --target replay -j2
(cd ref/native && ./replay "$J" - ../checkpoint.state ../inputs 2200)
for f in media.tsv pixels eeprom; do cmp "ref/$f" "ref/native/$f" || exit 1; done
python3 -B "$P/compare_waits.py" ref ref/native 2200
```

La reference 1800–2200 exécute 533 664 000 pas et 0 exception. Le projet
AOT contient 8 497 sites ARM. Les quatre boucles stables demandent
respectivement 246 995, 6 246, 4 871 et 1 799 attentes (0, 1, 0 et 1
lecture indisponible). Le natif exécute 102 987 072 pas, sans repli ni
exception. Les 400 VBlank concordent pour les cycles, le CPSR et les seize
registres ; les 400 images, les 173 719 couples stéréo, l’EEPROM, les
registres, le CPSR et la SDRAM finale concordent aussi. Aucun site
`paired` n’est exécuté par cet extrait.

Le premier passage complet a révélé un unique échantillon stéréo différent
à la trame 1864 (15/15 contre 0/0), avec pourtant les mêmes dates, le même
PC et le même état final. La cause était hors des attentes : le runtime
faisait lire la mémoire par le DMA audio après une écriture du programme
survenue après l’échéance du transfert. `M0_GP32_AUDIO_FED` réserve
désormais cette approximation aux cibles lentes ; elle est désactivée par
défaut, et `test_s3c2400` compare les échantillons entre `s3c2400_step` et
`s3c2400_run` autour d’un tampon réécrit. Ce parcours valide le son avec le
mode fidèle, sans mesure de vitesse ni preuve sur console.

<a id="etape-3-portage"></a>
## Étape 3 du portage ARM — attentes portées GP32/GBA (27 décembre 2026)

Sans modifier le cœur ARMv4T commun, le mode explicite `M0_ARM_PORT` porte
les attentes restantes et les accès périphériques mesurés (`3becc9b7`,
`db4ae7a3`) : GBA `arm_poll` et boucles itérées Thumb/ARM en C sans fetch,
soupape `gba_port_backedge` globale ; GP32 `paired_poll` et `poll_loop` itéré
sans débit de budget, 16 cycles par accès MMIO via le global
`m0_arm_port_run` hors état sérialisé. Les tests `test_waits.py`,
`test_gba_waits.py` et `port_exits.c` complètent la couverture
(`be93c3e5`), avec 10/10 tests memscan et 11/11 GBA m0boy.

Rejeu port GP32 : j58 601–606 concorde sur les images, le son, l’EEPROM et
les cycles par VBlank (3 786 944 pas contre 8 004 960, zéro repli) ; j59
1800–2200 exécute 139 525 106 pas contre 533 664 000 sans repli, avec des
images identiques jusqu’à la trame 1810 puis divergence audio à 1810 et
visuelle à 1811. La grille matérielle des timers est pourtant identique
(période 67 584 cycles) : sur 12 trames, le fidèle traite 234 échéances par
source contre 237 pour le port, car les sections critiques du fidèle coûtent
des cycles et regroupent les bits en attente, tandis que le port sans
comptage de cycles traite chaque échéance. C’est une limite intrinsèque du
modèle port (pas une attente manquée), avec les délais logiciels non exacts
et une synchronisation HBlank/VBlank par le prochain événement matériel.
Preuves détaillées dans le
[journal GP32](JOURNAL.fr.md#étape-3--attentes-portées-et-validations-longues-27-décembre-2026).
Prochaine action : étape 4 du portage ARM (adresses constantes, périphériques
et DMA directs).


<a id="etape-4-portage"></a>
## Étape 4 du portage ARM — adresses constantes et périphériques directs (27 décembre 2026)

En mode explicite `M0_ARM_PORT` (`m0boy 197205c1`, tests `memscan 55342087`),
les émetteurs GBA et GP32 propagent les constantes de registres entre
instructions (ALU immédiates, décalages, littéraux PC lus dans l'image) et
spécialisent les chargements/stockages ARM et Thumb à adresse constante avec
garde sur le registre de base et repli sur le chemin générique. GBA appelle
directement EWRAM/IWRAM, les registres IO (effets de lecture et DMA
immédiat/différé/fin/IRQ) et palette/VRAM/OAM via `gba_fixed_access`,
`gba_io_access` et `gba_video_access` ; GP32 appelle directement SDRAM et MMIO
(DMA et forfait port de 16 cycles) via `gp32_direct_bus`/`gp32_fixed_arm`/
`gp32_fixed_thumb`. MMU, observateurs, tampon d'écriture, alignement, ROM et
sauvegardes gardent le bus fidèle ; le modèle fidèle par défaut n'émet aucun
chemin direct.

Validations : 20/20 tests m0boy ciblés (dont le nouveau `gba_fixed` et un DMA
GP32 direct dans `s3c2400`), 10/10 tests memscan ciblés, `test_waits.py` et
`test_gba_waits.py` rc=0 ; rejeu port GP32 j58 601–606 identique au fidèle
(pixels, EEPROM, `media.tsv`, 3 786 944 pas, zéro repli). Limites : propagation
linéaire sans spécialisation LDM/STM ni accès directs hors mode port. Preuve
détaillée dans le
[journal GP32](JOURNAL.fr.md#étape-4--adresses-constantes-périphériques-directs-et-dma-27-décembre-2026).
Prochaine action : étape 5 (fonctions C, registres locaux, appels directs).


<a id="etape-5-portage"></a>
## Étape 5 du portage ARM — fonctions C, registres locaux et appels directs (27 décembre 2026)

En mode `M0_ARM_PORT` (`m0boy c7896789`, tests `memscan 780982d2`), les cibles
de `BL` ARM et de paires `BL` Thumb sont analysées en fonctions feuilles
acycliques et émises en fonctions C avec registres locaux `r[]`/`psr`,
matérialisés aux retours, sorties d'événement et exceptions. ARM et Thumb
couvrent ALU, transferts simples, branches directes, `BX LR`/`MOV PC,LR` et
`PUSH`/`POP` Thumb. Les appels directs portent une garde des mots de code
(SDRAM GP32, RAM/ROM GBA) et de l'état (MMU, observateurs, budget) ; une garde
en échec ou un code modifié retombe sur l'aiguilleur résiduel, qui garde les
appels indirects, les fonctions non feuilles (appels internes, boucles,
indirects, `LDM/STM`, MUL, SWI/coprocesseur) et les entrées inconnues.

Validations : 20/20 tests m0boy ciblés, 10/10 tests memscan ciblés,
`test_waits.py`/`test_gba_waits.py` rc=0 ; fixtures GBA ARM/Thumb et fonction
IWRAM modifiée avec dumps identiques au fidèle ; GP32 port_exits vérifie la
garde en échec et le repli interprété du code modifié. Preuve détaillée dans
le
[journal GP32](JOURNAL.fr.md#étape-5--fonctions-c-registres-locaux-et-appels-directs-27-décembre-2026).
Prochaine action : étape 6 (validation élargie et mesures).


<a id="etape-6-portage"></a>
## Étape 6 du portage ARM — validation complète et coût hôte (27 décembre 2026)

Validation des livraisons des étapes 3–5 en mode `M0_ARM_PORT` sur les
parcours disponibles. GP32 Pinball Dreams HLE direct : j58 601–606 donne
pixels, EEPROM et `media.tsv` identiques au fidèle, cycles/exceptions/CPSR et
r0–r14 identiques aux VBlank, 57 octets de SDRAM différents, `8 004 960`→
`3 786 944` pas, zéro repli/exception ; j59 1800–2200 donne cycles VBlank
identiques, EEPROM et nombre de couples stéréo identiques, mais divergence
audio dès 1810 et images dès 1811, due à la coalescence d'IRQ de timers déjà
mesurée (234 contre 237 échéances par source sur 12 trames). Deux autres jeux
ZPK (`Dyhard`, `Dungeon and Guarder`) : audio/EEPROM/cartes et images finales
identiques, écarts transitoires d'images sur 4–5 trames, zéro repli/exception ;
`Little Wizard` n'a pas été validé (quota `/tmp`). GBA : fixtures ARM/Thumb,
code modifié, DMA et `gba_video_choice` ok ; fixture vidéo en port : son
identique, trames 2–24 identiques, trame 1 à 33 octets près, `interpreted=0`.

Coût hôte (`perf stat -e instructions:u`, avec hachage média GP32) :
- GP32 j58 : `7 213 293 105` instructions / `0,675 s` fidèle contre
  `298 863 578` / `0,0656 s` port (901,1→78,9 host/pas) ;
- GP32 j59 : `470 741 726 820` / `36,68 s` contre `21 606 704 620` /
  `1,919 s` (882,1→154,9 host/pas) ;
- `Dyhard` : `82 580 121 458` / `13,73 s` contre `69 948 836 407` / `6,88 s` ;
- `Dungeon and Guarder` : `102 356 366 802` / `9,56 s` contre
  `92 679 847 538` / `8,82 s` ;
- GBA vidéo 24 trames : `243 234 483` / `0,0218 s` contre `153 176 591` /
  `0,0169 s`.

Preuves détaillées dans le
[journal GP32](JOURNAL.fr.md#étape-6--validation-complète-et-coût-hôte-27-décembre-2026).
Limites restantes : écarts transitoires d'images, SDRAM non identique,
divergence j59 par timers, portée des accès directs/fonctions feuilles, coût
hôte encore élevé sur les ZPK, sauvegarde GBA persistante non couverte par une
fixture port, `Little Wizard` à valider.


<a id="etape-7-portage"></a>
## Étape 7 du portage ARM — fonctions étendues, attentes HLE et coût hôte (27 décembre 2026)

En mode explicite `M0_ARM_PORT` (`m0boy 86d78b47`, tests `memscan 530c41ff`),
les fonctions formées ARM/Thumb couvrent les appels directs internes, les
boucles rétroactives bornées, `MUL`/multiplications longues, `LDM/STM` et les
transferts conditionnels, avec garde de code/état et repli aiguilleur pour
les formes non prouvées. Le runtime GP32 fait avancer directement l'horloge
jusqu'au prochain événement d'affichage lors des attentes HLE de flip/palette
au lieu d'exécuter un SWI par cycle simulé. Les tests GP32 couvrent appels
internes, boucles/soupape, `MUL`, `LDM/STM`, `STM` avec `PC`, transferts
conditionnels et garde en échec ; GBA ajoute `multi.gba` (ARM/Thumb avec
appels internes, boucles et `LDM/STM`) avec IWRAM/images/son identiques au
fidèle.

Validations : `test_waits.py`/`test_gba_waits.py` rc=0, 21/21 tests m0boy
ciblés, 10/10 tests memscan ciblés. GP32 : j58 601–606 identique au fidèle
(pixels, EEPROM, média, registres/cycles VBlank ; 3 790 202 pas port contre
8 004 960, zéro repli) ; j59 1800–2200 garde la divergence connue de
coalescence d'IRQ de timers (audio 1810, images 1811, CPSR/r0–r14 1811–1812)
sans repli, 127 515 567 pas contre 533 664 000. Les jeux ZPK `Dyhard` et
`Dungeon and Guarder` gardent images finales/audio/EEPROM/carte identiques
avec les mêmes écarts transitoires d'images. Les mesures `perf stat -e
instructions:u` des ZPK, corrigées du processus Python de synchronisation de
carte (mesures sur image `.smc` directe, hachage média activé), donnent :
`Dyhard` `16 447 322 176` / `1,302 s` fidèle contre `1 051 392 151` /
`0,2066 s` port (×15,6 instructions, ×6,3 temps) ; `Dungeon and Guarder`
`15 658 171 122` / `1,249 s` contre `1 148 146 995` / `0,2195 s` (×13,6,
×5,7). Preuves détaillées dans le
[journal GP32](JOURNAL.fr.md#étape-7--fonctions-étendues-attentes-hle-et-coût-hôte-27-décembre-2026).
Limites : formes non formées (indirects, SWI/coprocesseur, `LDM/STM` avec base
dans la liste et writeback), `Little Wizard` à valider, divergence j59 par
timers, écarts transitoires d'images, SDRAM non identique, sauvegarde GBA
persistante non couverte.


<a id="etape-8-portage"></a>
## Étape 8 — validation de Little Wizard (28 décembre 2026)

Validation du port ARM (`M0_ARM_PORT`, `m0boy 6af54083`) sur
`Little Wizard (eng).zpk`, état 10, trames 11–40, avec une image SmartMedia
`.smc` directe (la carte répertoire échoue à la synchronisation FAT après les
écritures du jeu). Fidèle et port donnent des pixels, un audio, une EEPROM, un
`media.tsv` et un `card.hash` identiques sur les 30 trames, avec seulement
19 octets de SDRAM différents et le même état final registres/CPSR ; cycles et
exceptions VBlank identiques, 6 lignes VBlank différant transitoirement sur
CPSR/r0–r14. Le port exécute `7 065 935` pas contre `20 012 400` sans repli
ni exception. `perf stat -e instructions:u` avec hachage média : fidèle
`12 447 169 465` instructions en `0,9819 s` contre port `1 114 988 402` en
`0,2390 s` (×11,2 instructions, ×4,1 temps). Preuve détaillée dans le
[journal GP32](JOURNAL.fr.md#étape-8--validation-de-little-wizard-28-décembre-2026).
Prochaine action vérifiable : fixture GBA d'écriture persistante de sauvegarde.
