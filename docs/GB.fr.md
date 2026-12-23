# Plateforme Game Boy

L'état actuel de la plateforme, sa référence matérielle et le chantier du boot
ROM simulé (HLE) sont tenus dans [`platform/gbc/`](platform/gbc/README.fr.md) :
ce fichier reste l'étude générale et l'historique.

L'outil de désynchronisation propose un profil SNES BizHawk 2.5.2
Libsnes avec RAM initiale aléatoire et repère VBlank à la ligne 225.
Voir [le rejeu SNES](DESYNC.fr.md#pilote-externe-et-rejeu-snes).

L'amorçage des banques ROM utilise les registres propres à chaque contrôleur :
bits hauts MBC1 et MBC5, adresse de sélection MBC2 et remise à zéro du
neuvième bit MBC5. Une banque impossible à afficher est signalée au noyau au
lieu de produire une graine dans une autre banque. Ce chemin commun au DMG et
au CGB reste à valider.

Pour le DMA OAM CGB dont l'adresse source est dans `$E000–$FFFF`, l'observateur
utilise l'adresse miroir WRAM effectivement lue par le runtime. La provenance
de la copie ne confond donc plus les plages `$FE00–$FFFF` avec l'OAM ou les E/S
du processeur. Ce comportement du runtime reste à valider sur matériel.

Les écritures de recherche qui modifient directement une RAM CGB invalident
la provenance de l'octet physique concerné, y compris par un miroir ou dans
une banque sélectionnée. Une écriture sans effet conserve cette provenance.
Ces mutations ne sont pas comptées comme des écritures du programme. À valider.

La clé de déduplication d'état GB inclut les cycles CPU et le numéro de trame,
en DMG comme en CGB : deux échéances identiques ne désignent pas le même état
si l'horloge courante diffère. Cela réduit les évictions de boucles dépendantes
du temps, au prix de davantage d'états conservés. La clé reste un condensat,
pas une comparaison octet par octet. À valider.

Les sondes LY et STAT injectent leurs alternatives dans la lecture effective,
donc aussi dans les calculs et les lectures indirectes, en DMG comme en CGB.
LCD actif, LY explore les 154 lignes et STAT les combinaisons de mode et de
coïncidence en conservant ses bits hauts ; LCD arrêté, les valeurs sont
contraintes à son état. Ces combinaisons constituent une surapproximation de
l'instant vidéo, pas une simulation des événements PPU correspondants. À valider.

Pendant une exécution d’essai, les écritures invalident la provenance RAM
locale et les copies DMA la propagent dans le snapshot alternatif, sans
ajouter d’observations au chemin courant. À valider.

Le transfert série à horloge interne décale maintenant SB bit par bit et
conserve son avancement dans les snapshots ; une désactivation annule son
échéance. Les entrées non connectées valent 1. À valider en DMG et CGB.

La réinitialisation des instances GB remet à zéro les entrées et temporisations
internes, le compteur de trames et la mémoire miroir de compatibilité ; les
réglages de synchronisation du film restent configurables. À valider.

La recherche crée des fourches distinctes pour les cinq sources IRQ GB
(VBlank, LCD, timer, série et joypad) lorsque chacune est activée ; leur
identité est conservée dans la déduplication. La variation temporelle peut
retarder leur arrivée de une ou deux instructions. Comportement à valider en
DMG et CGB.

Le décodage observé au début d’une instruction utilise le bus CPU, y compris
pour le code exécuté en VRAM ou HRAM et les conflits avec le DMA OAM.
La fenêtre de décodage du noyau utilise elle aussi le bus pour ces adresses ;
les registres d'E/S restent lus par la vue d'inspection pour éviter des effets
de bord anticipés. Les octets de la fenêtre sont échantillonnés au même instant,
sans prédire l'évolution du DMA pendant les cycles de l'instruction. Cette
modification reste à valider en DMG et CGB.

Les snapshots préservent aussi les échéances de PPU et d’entrée différée,
les temporisations d’interruption et le DMA OAM lorsqu’il est activé. Le
changement de vitesse CGB suspend DIV et les fronts du timer pendant ses
8200 cycles ; le verrouillage vidéo et le rendu pendant cette pause restent
à modéliser. Ces changements ne sont pas encore validés.

Travail CGB en cours : la compilation neuve active désormais le runtime CGB
par défaut ; `-DDP_GBL_CGB=0` conserve une compilation DMG indépendante.
Les blocs HDMA/GDMA réellement transférés sont transmis à l'observateur de
copies et les snapshots conservent le transfert HDMA en attente. Les lectures
d'inspection respectent la banque WRAM courante ; pour une cartouche CGB, la
clé de projection inclut l'état machine afin de ne pas fusionner des banques
différentes. Ces changements restent à valider sur les deux configurations ;
ils ne garantissent pas à eux seuls une émulation intégrale du matériel CGB.
Les indices de provenance WRAM et VRAM CGB distinguent les banques physiques, y
compris depuis les instances clonées ; les adresses miroir pointent sur les
mêmes indices. La RAM miroir reste exécutable en DMG comme en CGB et partage
son indice de provenance avec la WRAM. En CGB, la provenance des copies
verbatim suit désormais chaque snapshot, y compris les transferts DMA ; les
autres plateformes conservent encore le tableau partagé entre fourches.
La RAM cartouche possède elle aussi un indice physique, y compris les petites
RAM et leurs miroirs. Pour les quatre bits de RAM MBC2, une provenance verbatim
n'est retenue que si les bits hauts lus restent identiques à ceux de la ROM.
La RAM désactivée et les registres d'horloge sélectionnés ne sont pas assimilés
à des octets de RAM. Les types MBC3 avec horloge disposent des registres et du
verrouillage RTC ; les autres types MBC3 n'exposent pas ces registres. Sans
horloge hôte, le runtime avance cette horloge selon les cycles émulés, à raison
de 4 194 304 cycles par seconde en vitesse normale et du double en vitesse CGB
rapide ; la fraction de seconde est conservée dans le snapshot, même LCD éteint.
Ces comportements restent à valider en CGB et DMG.
Cette provenance augmente la taille
brute de chaque snapshot CGB de 448 Kio plus quatre fois la taille de la RAM
cartouche ; le tampon de compatibilité echo ajoute 8 Kio aux snapshots GB
des deux modes. Le spool peut les compresser. La validation reste à effectuer.
Le port série utilise aussi l'horloge rapide CGB lorsque SC bit 1 est armé ;
le chemin DMG conserve son horloge et son masque de lecture habituels. La
lecture d'inspection de la VRAM choisit la banque courante même lorsque les
accès CPU passent par le chemin lent. Ces deux corrections restent à valider.
Les copies OAM directes sont également transmises à l'observateur en modes
DMG et CGB ; le cache d'événements est invalidé au changement d'état HDMA.
En mode CGB, le DMA OAM avance maintenant par octet sur 160 cycles machine,
arbitre les accès CPU par bus et conserve son avancement dans les snapshots ;
le comportement DMG existant est conservé. Le rendu pendant le transfert
et les cas de redémarrage restent à valider. En CGB, les accès CPU bloqués
par le DMA ou par la PPU ne sont plus attribués comme lectures ou écritures
effectives à la couverture.
Un transfert VRAM s'arrête à la fin de la fenêtre au lieu de reboucler au
début ; l'état exact des registres lors de ce débordement reste incertain.
Le HDMA est suspendu pendant l'attente `HALT` ; cet état d'attente est inclus
dans le snapshot pour qu'une reprise depuis une trame ne relance pas le CPU.
Ce comportement et ses interactions avec les interruptions restent à valider.
Les registres de palette respectent l'interdiction d'accès en mode 3 et leur
auto-incrément, et les masques des registres CGB infrarouge et FF6C/FF72–FF75
sont pris en compte. L'entrée infrarouge ne reçoit pas encore de signal
externe concret ; les sondes explorent ses deux niveaux à la lecture et les
256 valeurs des registres PCM. La valeur alternative est injectée dans le
bus avant l'exécution du calcul SM83, y compris pour les lectures suivies
d'opérations arithmétiques ou de manipulation de bits. Pour une liaison série
DMG ou CGB, les lectures de SB donnent aussi lieu à des variantes de réception,
y compris après une transmission à horloge interne et l’acquittement de son
interruption. À horloge externe, SC propose également la fin de transfert. Ces
fins sont aussi possibles depuis une fourche d'interruption série : SC passe
alors à l'état terminé et SB reste ouvert aux variantes de réception. Ce chemin
est disponible en CGB et en DMG ; il reste à valider. Les variantes de sonde
ne remplacent pas une simulation audio ou une liaison IR.
Leurs exécutions d'essai ne produisent plus d'observations de couverture ou
de copies sur le chemin concret ; seul l'état alternatif mis en file compte.
Pour les cartouches CGB, le runtime avance l'audio lors des accès aux
registres et des synchronisations matérielles, même sans sortie sonore ; les
registres PCM exposent les sorties numériques courantes et la fraction de
temps est conservée dans les snapshots. La synthèse reste approximative et
non validée au cycle.
Le rendu CGB utilise la priorité des sprites par indice OAM après amorçage.
OPRI est lisible et modifiable, mais seule sa valeur avant le verrouillage de
la ROM d'amorçage détermine la priorité ; les écritures ultérieures ne la
changent pas ([SameBoy BESS](https://github.com/LIJI32/SameBoy/blob/master/BESS.md)).
L'amorçage spécial PGB n'est pas émulé.

Correctifs du noyau en cours : les fenêtres de décodage disposent de dix
octets pour les instructions longues 68000, la propagation des immédiats
SM83 distingue les octets hauts et bas, et un plafond nul d'amorces de
fermeture signifie bien sans plafond. Le réarmement des sondes recalcule
les valeurs RAM et les fourches IRQ réarmées sont conservées. Les écritures
de registres mapper déclarés déclenchent les fourches de banques ; leur
priorité est évaluée dans le mapping sauvegardé et leur plafond est levé en
mode non borné. Validation et autres travaux du plan restent en cours.
En mode non borné, le budget de chemin règle désormais un quantum de
répartition : il ne supprime plus le chemin à son expiration. Une variante
de sonde peut aussi être réarmée sans le plafond de contextes borné, et les
checkpoints TAS et sessions ne sont plus limités à 32. Une variante
de rejeu depuis un checkpoint utilise désormais une séquence de touches
pseudo-aléatoire reproductible par groupes de quatre trames. Une variante
de banque refusée par le plafond borné ne consomme plus sa clé de déduplication.
Avec un répertoire d'état, les variantes bancaires au-delà du plafond sont
reportées dans la frontière ; la fixture `core_bank_deferred` vérifie leur
reprise et l'exécution dans les banques correspondantes.
Le répertoire de reprise contient désormais une identité SHA-1 de l'image
ROM, du backend, de l'ISA et de la taille d'état ; une incompatibilité arrête
la reprise avant lecture de la frontière. Un ancien répertoire sans identité
reste accepté avec un avertissement : son identité antérieure ne peut pas
être vérifiée. Cela ne garantit pas encore une transaction commune à tous les
fichiers du checkpoint.
La déduplication d'état en mode non borné distingue aussi les chemins forcés
des chemins naturels : un passage forcé ne coupe plus la reprise naturelle.
Les évictions heuristiques par cellule et projection restent désactivées en
non borné, y compris après reprise des cellules archivées. Sur la fixture
MD `fix_md_alias`, leur retrait révèle une multiplication de chemins forcés ;
le test de reprise isole donc la frontière en refusant les nouvelles fourches.
La maîtrise de cette multiplication sans perdre de couverture reste à traiter.
La table des amorces statiques ne confond plus une longue chaîne de collisions
avec un doublon et incorpore les 32 bits de l'index ROM à sa clé hachée ; le
plafond de capacité est levé en mode non borné. La clé reste un condensat,
pas une preuve d'égalité complète des états.
La reconnaissance d'un dispatch indirect est maintenant fournie par `DpIsa`
pour SM83, Z80, 6502 et HuC6280 ; les tests de l'interface et les fixtures de
tables continuent de passer. Le balayage arrière des chargements HL/IX/IY
reste spécialisé dans le noyau et doit encore être déplacé vers l'ISA.
Les appels et retours conditionnels SM83 et Z80 disposent d'une issue
alternative exécutée par la machine avec l'indicateur inversé ; le snapshot
inclut les effets de pile. La fixture `core_condstack` vérifie les deux
formes sur GB et SMS. Une alternative d'appel saturée est reportée, puis
reprise depuis la frontière avec sa profondeur d'appel, vérifiée par la
fixture `core_condstack`.
Une écriture RAM observée invalide la source ROM précédemment attribuée à
cette cellule avant de chercher une nouvelle copie ; `core_wram_overwrite`
épingle le cas d'un octet copié puis remplacé. Les tableaux de provenance
restent partagés entre chemins : leur restauration avec chaque snapshot
reste à implémenter pour une attribution fiable entre fourches et workers.
Quand l'image ROM est disponible, une attribution est aussi refusée si les
valeurs ROM et RAM diffèrent ; la fixture `core_wram_fork_source` reproduit
le cas d'une fourche créée avant une copie. L'égalité seule ne prouve pas la
provenance et ne remplace pas son rattachement au snapshot.

Rips GBS (Game Boy Sound Format, `--gbs FILE` / `--gbs-fetch [NAME]`, 0.332.0) : le rip du
moteur musical du jeu est récupéré de gbs.joshw.info (index Apache parcouru par nom
normalisé, archive `.7z` dépaquetée par le binaire `7z` dans `<gbs-dir>/<nom normalisé>/`,
défaut `output/gbs` ; données non fiables, seuls des noms de base `.gbs` sont relus), vérifié
contre la ROM chargée, puis ses points d'entrée confirmés de l'en-tête (init, play) deviennent
des graines du noyau comme de l'ancien moteur. Deux modes de vérification : par banque
(correspondance alignée rip↔ROM, score d'octets égaux, seuil `DEEPEEL_GBS_MATCH` 90 %) ; ou,
quand aucune banque n'est identique — les rips sont souvent une extraction contiguë du moteur
au milieu d'une banque, avec des fragments de ripper à la place du code de sync — relocalisation
par vote de fragments exacts de 16 octets : le delta ROM-données dominant dit où vit le bloc,
et init/play sont projetés par le vote local des fragments qui les entourent (± 512 octets,
≥ 3 voix concordantes, majorité). Jamais silencieux : rapport complet (banques, fragments,
votes) et échec dur si aucune graine ne se projette.

0.334.0 : index musical `--music-index [FICHIER]` (défaut `output/music_index/music_index.bin`,
DPMDX002 produit par `tools/music_index.py export --bin`, hors dépôt) : les bases du ripper
BAB et les rips locaux fusionnés deviennent une source de graines confirmées sans `--gbs`
manuel. Trois paliers de recherche sur le dump chargé : CRC32 exact (les bases enregistrent
les CRC de dumps), titre d'en-tête normalisé (sources latines seulement — les titres
japonais se normalisent en rien), puis identité de jeu : les sœurs `game_key` de chaque
touche, c'est-à-dire tous les dumps/régions/formats du même jeu. Les `init_rom`/`play_rom`
précalculés de chaque entrée GB trouvée rejoignent les graines GBS ; le journal nomme le
palier qui a porté chaque graine (crc / title / game — un transfert par identité de jeu est
une preuve plus faible qu'un CRC de dump exact, jamais mélangé silencieusement). Banque 0
décodée directement (`$0000-$3FFF`), les autres banques par la fenêtre `$4000-$7FFF`.
Super Mario Land (observations de l'outil) : le dump (World) touche au palier crc (play
banque 3 $66F2, rip V1.0) et au palier jeu (play banque 3 $65F2, rip Rev A) ; la Rev A
inverse les deux paliers pour les mêmes deux graines ; Zelda US : absent de l'index,
journalisé, aucune graine. Mesure de couverture à 20 M pas (la session attract s'épuise à
~7 M) : sans scan de pointeurs, les graines de l'index exécutent 113 octets de plus
(11284 → 11397, zéro perdu) dont 98 dans la zone moteur bank 3 $6600-$6900 — 0 octet sans
les graines, 98 avec ; avec le scan à 40 000 graines (alors actif par défaut, coupé depuis la 0.560.0), +1 octet seulement
(605 → 606 dans la zone moteur) : le scan spéculatif atteint déjà le moteur, les graines
de l'index y restent le contrepoint confirmé. `DEEPEEL_MIDX_DEBUG=1` liste chaque entrée
touchée avec son palier, sa position et sa clé de jeu.

0.335.0 : les 1780 lignes 2010 (chunks `romStart:destStart-romEnd:destEnd`, 4 champs, bornes
inclusives, espace data) sont projetées à leur tour — avant, leur forme différente les
faisait toutes sauter. Validation croisée contre les sœurs 2022 du même `game_key` et même
CRC de dump : 516/531 play exacts en projection directe. En repli seulement (aucun range ne
couvre l'adresse, toutes les chunks de la ligne partagent une base `rom0-dest0` — une seule
extraction contiguë), un **play** dans la zone de stub du ripper se projette par cette base :
241/259 exacts contre les sœurs 2022. Le repli ne s'applique **pas** à init (1/14 : l'init du
rip est le stub du ripper, la projeter semerait 93 % d'adresses fausses) — init reste en
projection directe (8 lignes 2010). Totaux du catalogue : 225 init_rom, 2245 play_rom
projectés. Super Mario Land : les play 2010 repliés coïncident exactement avec les play 2022
directs (0xE6F2 / 0xE5F2), couverture inchangée (98 octets de moteur exécutés, sans scan) ;
débloquer le moteur entier demanderait de semer init avec le numéro de chanson dans A,
capacité noyau qui n'existe pas encore.

0.336.0 : le noyau sait désormais préparer les registres d'une graine. `DpCoreConfig.seed_regs`
(parallèle à `seeds`) porte par graine un A et un SP à poser sur l'état de départ avant la mise
en file (`0xFF`/`0xFFFF` : inchangés) ; `DpMachine.seed_regs` est le crochet machine (implémenté
pour le SM83 et le Z80 ; une machine sans crochet est comptée dans `seed_regs_absent`, jamais
silencieusement). C'est la capacité qui manquait à l'apport musical : l'appel d'init conventionnel
porte le numéro de chanson dans A. Les graines init en profitent — `--gbs` pose A = premier
morceau du rip, `--music-index` pose A = chanson 0 et SP = `stack` du rip quand consigné ; play
reste sans registre. La limite de 0.335.0 est levée pour les entrées dont `init_rom` est projeté
(225 au catalogue) ; Super Mario Land reste sans graine init (son init 2010 est le stub du
ripper, non projetée). L'extraction des graines **et toute la chaîne CLI** (`--music-index` :
chargement de l'index, CRC du dump brut, paliers, ligne de rapport unique avec le compte
init, `DEEPEEL_MIDX_DEBUG`) sont partagées à toutes les plateformes dans
`src/core/music_index_seeds.c` — GB ne garde que le titre d'en-tête normalisé et la
provenance par entrée (`[palier] source/format: init X, play Y`, inchangée). Le câblage Z80
est documenté dans [Z80.fr.md](Z80.fr.md), les rapports NES/PCE dans leurs docs — l'apport
devient multi-plateformes, un seul chemin de code.

0.336.1 : le couple (rip, dump) vérifié devient de la connaissance réutilisable. Quand
`--gbs` vérifie un rip contre la ROM (per-bank best match, fragments), il écrit un sidecar
`<rip>.verified` — une ligne par dump vérifié : CRC32 du fichier brut (la clé du palier crc
de l'index), banque ROM de chaque banque du rip, `init_rom`/`play_rom` en `dp_rom_index`.
Le build de l'index (`tools/music_index.py`) ingère ces lignes : l'entrée du rip porte les
CRCs vérifiés et ses points d'entrée en espace ROM, exactement comme les lignes BAB — le
fait vient d'être prouvé par l'outil au lieu d'être lu dans une base. `--music-index` seul
re-sème alors le jeu au palier crc, sans `--gbs`. Au passage : `--gbs-fetch` ne casse plus
sur les apostrophes des noms de rips (« Link's Awakening » — l'URL passée au shell était
refermée par le `'`). Zelda - Link's Awakening (France), 20 M pas (observations de l'outil) :
le rip joshw `DMG-ZL-FRE` (même dump que la ROM) vérifie 3 banques byte-identiques à 100 %
(init banque 26 $7FC8, play $7FCD, 96 morceaux) et porte la couverture 54,2 % → 55,5 % ;
les sœurs GER/JP du même archive restent comptées sans point d'entrée tant qu'aucun dump
les a vérifiées — jamais silencieuses.

0.337.0 : la vérification devient batch et multi-plateformes. `tools/rip_verify.py` applique
toute la bibliothèque de rips locale (gbs/nsf/nsfe/hes/kss de `output/gbs` et `output/joshw`)
à chaque dump de sa plateforme (en-têtes iNES/copieur retirés pour la comparaison, CRC sur le
fichier brut pour l'index) : vote de fragments 16 octets par segment de banque, et un point
d'entrée n'est consigné que si **ses propres octets sont verbatim dans le dump** — la tête
d'un rip dont `init == load` est souvent le stub du ripper (Super Mario Land : 23/24
fragments verbatim, le seul qui échoue est l'offset 0 → play consigné, init refusé). Le
palier crc de l'index binaire passe à des **paires plates (crc, position)** : une entrée
porte désormais tous ses CRCs de dump (les lignes BAB en enregistrent jusqu'à 4 — les
CRC2-4 étaient perdus à l'export ; un rip vérifié en porte un par dump vérifié), le lecteur
C les mappe par `dp_midx_crc_pos`. Effet mesuré : le moteur musical de Zelda - Link's
Awakening étant partagé entre régions, les rips FRE/GER/JP se vérifient tous dans les dumps
France **et** USA/Europe (init banque 26 $7FC8, play $7FCD) et les lignes BAB jusque-là
invisibles au palier crc apparaissent ; Super Mario Land (World) sème 3 plays ($66F2 BAB
crc, $6662 notre rip par palier titre, $65F2 BAB par identité de jeu), sans init de stub.

0.338.0 : la preuve voyage entre régions. `rip_verify.py --translate` relit le bloc moteur
de chaque ligne BAB **dans son dump source** (les chunks disent où) et le re-localise par
vote d'octets dans chaque autre dump local de la plateforme ; la traduction n'est écrite que
quand tous les segments retrouvés partagent **un même décalage** (le moteur est contigu dans
une région — le décalage est mesuré, jamais deviné) et que les octets du point d'entrée ont
voyagé verbatim. Le build clone alors la ligne pour le dump traduit (mêmes provenance et
sœurs, chunks/init_rom/play_rom translatés). Mesuré au premier passage : 333 traductions
depuis 3 985 lignes — Alex Kidd in Miracle World (UE), dont le CRC n'est dans aucune base,
sème désormais 2 points d'entrée depuis la ligne MK3 japonaise (bloc à $8000 en J, $10000
en UE, décalage +$8000) ; Bomber Raid (UE) depuis ses lignes MK3 (+$1C000), etc. Le gain de
couverture reste à chiffrer par campagne (l'attract d'Alex Kidd/Ristar exécute déjà le
moteur à 3 M pas : 28,2 %/28,2 % et 50,6 %/50,6 % avec et sans graines — le contrepoint
confirmé, le gain attendu porte sur les attract qui ne jouent pas la musique).

0.339.0 : plus aucun prérequis — la vérification passe au runtime, sur toutes les
plateformes. `src/core/rip_verify.c` relocalise un rip par vote de fragments dans le dump
exploré (GBS délègue à `dp_gbs_verify` dont le verdict ne compte plus que les octets
informatifs du rip — le remplissage 00/FF égal des deux côtés ne prouve rien ; NSF/NSFE en
bloc linéaire, HES par banques 8 Ko à travers les pages MPR du header, KSS en linéaire) ;
quand l'index ne donne **aucune** graine, deepeel balaie la bibliothèque locale de rips
(`output/gbs`, `output/joshw`, ~7 s pour 1 625 rips grâce à un pré-écran par fragments),
sème immédiatement ce qui se prouve, et écrit le sidecar — le build suivant le met en cache
pour tout le monde. Pokémon Jaune (France), dont le titre d'en-tête ne matche aucun rip et
le CRC n'est dans aucune base, reçoit désormais ses 2 graines (init $212C, play $205C) au
runtime depuis le rip `DMG-APSJ-JPN.gbs`. Garde-fous mesurés : les fragments triviaux
(00/FF) ne votent pas, un point d'entrée n'est consigné que si ses propres octets ont
voyagé verbatim, et la recherche non guidée exige une banque alignée byte-identique (le
repli par fragments de `dp_gbs_verify`, 3 votes locaux, ne suffit pas seul — un faux positif
inter-catégories a été mesuré puis éliminé).

0.340.0 : la chaîne musicale sème sur **toutes** les plateformes — NES et PCE calculaient
les points d'entrée puis les jetaient (« this explorer seeds none of them yet ») ; Sega
`--core` ne les transmettait pas au noyau ; `seed_regs` n'existait que sur GB et Sega.
Désormais : `seed_regs` sur les machines NES (A/SP), PCE (A/SP) et MD (D0/A7), `--seed-banks`
générique via le nouveau hook `DpMachine.bank_view` (GB poke `$2000`/`$3000`, Sega
`seed_window`, NES registre du mapper — MMC3/MMC5 par deux fentes 8 Ko, PCE les deux pages
MPR du bloc à `$4000` ; MD sans objet, pas de mapper 68000), et le glue mutualisé
`dp_music_seeds_kernel` construit les trois tableaux parallèles du noyau pour chaque CLI.
La pc de chaque graine est **la fenêtre que le dump montre déjà** (les deux moitiés de
8 Ko sur NES — la résolution par `rom_index` évite de re-banquer NROM/fixe, ex. la banque
1 d'un NROM vit à `$C000`, pas à `$8000`), sinon `$8000`/`$4000` re-banquée par
`bank_view` ; une graine qu'aucune fenêtre ne montre est comptée, jamais silencieuse.
NES : `--seed-banks` s'étend à toutes les boards à fente `$8000` commutable (UxROM, MMC1,
Camerica, UN1ROM — `dp_nesmach_cross16`), plus le mapper 2 seul ; les graines musicales
entrent comme points d'entrée confirmés (`DP_NES_TREE_MUSIC`, compteur `music-rip seeds`),
PCE idem (`dp_pce_enter` page + pc, A/SP du rip). Bug corrigé au passage : le magic NSF
fait 5 octets (`NESM\x1a`), load/init/play sont donc aux octets 8/10/12 — l'ancien
décodage décalé d'un octet (Python et C) projetait des points d'entrée erronés dont les
octets arrivaient quand même à matcher verbatim (DuckTales : init $C37F au lieu de $C003) ;
le garde-fou `data_size` des sidecars accepte désormais l'en-tête de chaque conteneur
(112 GBS, 128 NSF, $20 KSS/HES, somme des chunks DATA pour NSFE) ; les lignes génériques
portent leur plateforme (`gbs`→GB, `nsf`→NES, `hes`→PCE, `kss`→KSS — format des rip MSX et
Sega 8 bits, accepté par les listes de plateformes Sega/MSX). Le tier affiché est le plus
fort qui a matché (crc avant game). Preuves (observations de l'outil, 300 k pas) :
Super Mario Bros. (World) — le rip `Super Mario Bros. … (NES)` vérifié dans le dump
(play ROM $72E0, banque 1 déjà visible à `$F2D0` dans la vue reset) sème les deux moteurs ;
le crawler joshw couvre `kss.joshw.info` (arborescence par système : Game Gear/, MSX/,
Master System/).

0.341.0 : les coupes « non-sens » passent au noyau commun (E2 de l'audit) et le semis de
vecteurs devient mutualisé (G1). `DpMachine` gagne deux hooks optionnels : `cut_pc` (exécuter
ici est absurde — GB écho `$E000-$FDFF` + OAM jusqu'à `$FF00`, Sega écho hors MSX, NES la
page registres `$2000-$401F` ; PCE/MD sans écho fixe) et `cut_sp` (la pile est hors de l'espace
RAM — GB `< $C000` ou `> $FFFE`, Sega `< $C000` (MSX `< $E000`), PCE `< $2000`, MD `< $FF0000` ;
NES sans objet, la page pile 6502 est toujours valide). Le noyau coupe le chemin **après**
l'exécution de l'instruction fautive (l'octet reste couvert — la sémantique exacte du moteur
GB, l'ordre inverse faisait perdre un octet au contrat de parité), comptée et imprimée
(`nonsense cuts: echo/I-O pc N, stack outside RAM N, padding slides N`), désactivable par
`--no-nonsense`. La glissade de padding est évaluée dans le noyau sans savoir-faire statique :
une instruction d'un octet `00`/`FF` dont les 32 octets voisins sont tous `00`/`FF` compte la
glissade, 4096 pas coupent (les vraies boucles de NOP courts restent vivantes). Et le noyau
sème désormais les entrées RST/IRQ de la registry de plateforme (`DpEntry`, champ `cell` :
GB entre directement aux stubs `$0000-$0078`, NES/PCE lisent l'adresse du handler dans la
cellule vecteur) comme démarrages forcés — `vector seeds (RST/IRQ registry entries) N` au
rapport, `--no-vectors` pour les couper ; un chemin de vecteur porte l'état réel de la
machine (pas d'inversion de flags) : la coupe taint `ret` ne s'y applique pas (bit `vector`
du Pending, propagé au spool). Motivation mesurée : sur `fix_branch`, la couverture noyau de
l'octet vecteur `$0040` venait d'un chemin poubelle (le `ret` de la pile zéro du boot qui
glisse dans le padding jusqu'au vecteur) — le semis de vecteurs la remplace proprement.

0.343.0 : le **typage data par destination devient commun** — la connaissance « ces octets
lus en ROM finissent dans la VRAM / l'OAM / la palette / les registres sonores » quitte les
drapeaux fins du seul explorateur GB (`DP_DF_*`) pour l'énum partagée `DP_DEST_*`
(`src/core/coverage.h`) et le hook machine optionnel `DpMachine.data_dest(addr)` :
GB (VRAM `$8000-$9FFF`, OAM `$FE00-$FE9F`, musique `$FF10-$FF25`, samples `$FF30-$FF3F`,
palette `$FF47-$FF49`/`$FF69`/`$FF6B`, SRAM `$A000-$BFFF`), NES (`$2007` VRAM ou palette
selon l'adresse PPU courante, `$4014` OAM, `$4011` sample DMC), Sega (PSG `$7E/$7F` et FM
GG `$F0/$F1` musique, port data VDP `$BE` graphismes), PCE (ports data VDC `$0104-$0107`
graphismes, PSG miroirs `$0800+` musique), MD (PSG `$C00011` musique, port data VDP
`$C00000-$C00003` graphismes, SRAM `$200000-$20FFFF`). Le noyau enregistre la destination
de la donnée que chaque octet ROM a alimentée (`DpCoreResult.dest`, un octet par index,
écrit par l'observateur de copies quand la donnée fraîchement lue part vers un registre
typé) et le writer de carte commun applique la teinte (`dp_map_apply_dest`) : quatre
nouvelles classes de carte `data-musique` / `data-sample` / `data-palette` / `data-vram`
avec leurs couleurs — **le type de donnée remonte enfin dans le PNG**, mutualisé sur
toutes les plateformes (preuve, observation de l'outil : Zelda Link's Awakening France,
noyau 400 k pas — 641 octets de données musicales teintés dans la carte). Les distinctions
qui demandent l'état interne d'un composant non exposé (CRAM vs VRAM du VDP Sega 8 bits) sont
documentées comme VRAM, pas devinées ; depuis 0.611.0 la donnée est aussi suivie à travers la RAM et la
carte compte huit types (`docs/COUVERTURE.fr.md` §4.2) ; le modèle GB fin (`DP_DF_*`) reste en place et
projette sur ces mêmes destinations.

0.345.0 : le **typage DP_DEST_* est câblé dans les moteurs legacy** — dernier item de la
phase 4 : chaque moteur porte désormais son tableau `dest` (un octet par cellule) et le
marque à ses sites de preuve existants. NES : les copies `$2007` (VRAM, ou palette quand
l'adresse PPU est dans `$3F00-$3F1F`), l'OAM DMA `$4014` et la chaîne ROM→WRAM→OAM (OAM),
le port DMC `$4011` (sample), les registres APU `$4000-$4013` (musique), les copies SRAM
`$6000-$7FFF` ; le rapport gagne une ligne `typed data: music/sample/palette/graphics`.
PCE : les copies VDC (`VRAM`) et VCE (`CRAM`). Sega : `copied()` projette l'espace de la
copie (VRAM/CRAM/SRAM — le `vdp_target()` du backend distingue déjà VRAM de CRAM, mieux
que l'approximation noyau) et les OUT PSG `$7E/$7F`/FM `$F0/$F1` marquent musique par
l'origine de l'accumulateur. MD : les lectures DMA VDP typées par le code de destination
de la commande (1/5 graphismes, 3 palette — le complément D5 de la norme), les mots
CPU→VRAM, et le typage sonore Z80 (DAC `$2A` → sample, le reste → musique) rejoint le
tableau commun. Les quatre cartes PNG legacy appliquent `dp_map_apply_dest`, et la carte
GB legacy projette ses drapeaux fins `DP_DF_*` sur les mêmes classes. Et E5 : le champ
`DpMachine.bank_shift` (géométrie de la fenêtre des tables de pointeurs, sm83/z80 = 14)
est déclaré par les machines et consommé par la marche statique bancarisée
(`closure_walk_img`/tables stride 3) au lieu d'un `bank×$4000` implicite. Preuves
(observations de l'outil) : Zelda GB legacy 679 musique + 656 sample ; Alex Kidd SMS
legacy 644 musique + 11 732 palette + 38 763 graphismes ; Raiden PCE 672 palette +
664 graphismes ; fixture MD DMA 192 graphismes.

0.333.0 : quand des banques matchent mais qu'un pc reste non projeté (une tranche de rip
trop courte pour le seuil — un rip qui commence au milieu d'un `$4000` dont la tête fait
56 octets), le vote de fragments porte désormais ce pc au lieu d'abandonner ; le vote ne
touche que les pcs non encore portés par une banque matched. Link's Awakening
(observations de l'outil) : le rip japonais DMG-ZLJ.gbs contre les ROMs française et
américaine identifie les mêmes banques moteur (27, 30, 31) et le vote projette init/play
en banque 26 $7FC8/$7FCD sur les deux régions comme sur le rip français DMG-ZL-FRE —
le moteur musical est identique entre dumps de régions différentes, l'annotation d'un rip
transfère donc par-delà le CRC de chaque dump.

Super Mario Land (observations de l'outil) : le rip DMG-MLA.gbs (18 pistes, load $65E4) n'a
aucune banque identique à la ROM (meilleure banque : 2 %) — le moteur vit en banque 3 (offset
ROM $66E2) et le rip l'a extrait en bloc contigu avec 176/402 fragments de 16 octets remplacés ;
le vote de fragments projette init $65E4 → banque 3 $66E2 et play $6662 → banque 3 $6760.
À 20 M pas, sans graines de pointeurs : naturel 208 dans les deux cas, forcé 737 sans graines
GBS contre 936 avec (+199 octets du moteur musical). Avec 40 000 graines de pointeurs (alors actives
par défaut, coupées depuis la 0.560.0), le scan spéculatif atteint déjà ces entrées (48 362 contre 48 361 forcés, écart dans
le bruit d'exécution) : les graines GBS sont un contrepoint confirmé au scan, pas un gain
quand il passe. La fixture verbatim (banque identique, 16 octets patchés) passe par la voie
banque ; la même fixture déplacée de $F0 avec un autre point de chargement passe par la voie
fragments (tests `gbs` et `core_gbs`).

L'explorateur MD compte à nouveau les lectures de registres matériels et de
RAM hors de la fenêtre cartouche ; ces accès ne sont plus pris pour de la SRAM.
Diagnostic du résidu : le rapport décrit les classes voisines de chaque plage
inconnue comme des indices, sans affirmer qu'elles en prouvent la cause ; la
catégorie `other` est également comptabilisée.
Les états différés GB conservent leur identifiant de choix sans le confondre
avec le marqueur de compression ; les images de file compressées sont
décompressées avant leur transfert vers les lots de frontière.
Dans le noyau générique, le rechargement de `frontier.bin` utilise maintenant
la même limite de file RAM que les nouvelles fourches : les états excédentaires
sont transférés vers le stockage temporaire sur disque. Si ce stockage est
indisponible, ils restent en RAM ; la sauvegarde de fin de run est encore
nécessaire pour les conserver après l'arrêt.
L'option `--frontier-lz4` compresse les états de `frontier.bin` pour réduire
l'espace nécessaire à la sauvegarde. La reprise et `frontier stats` lisent
aussi les sauvegardes brutes existantes. La reprise d'une sauvegarde compressée
conserve ce format.
Le noyau signale ce repli en RAM ; une erreur de lecture du stockage différé
interrompt l'exploration et renvoie un échec au lieu d'annoncer un épuisement.
Les graines d'entrée passent elles aussi par cette limite ; leur statut de
graine est conservé dans la frontière et lors du débordement. En mode
`--unbounded`, le noyau ne les écarte plus au seul motif que leur adresse a
déjà été exécutée.
Dans le noyau, `--unbounded` désactive les plafonds de pas, de visites et de
fourches, les arrêts sur durée et stagnation, ainsi que les coupes par cellules
et par transfert forcé ; l'élagage des deux issues déjà couvertes demeure.
Un chemin long cède périodiquement la place aux états en attente en conservant
son état machine ; le rapport et le résumé comptent ces passages de relais
(`cooperative_yields`). Les fourches peuvent ainsi avancer même quand le chemin
courant ne termine jamais.
Un `SIGINT` demande un arrêt coopératif : les chemins en cours rejoignent la
frontière et les sorties sont écrites. Sans `--state-dir`, le noyau crée
`<résumé-ou-texte>.state`, ou `deepeel-unbounded.state` sans sortie nommée.
La reprise restaure l'état machine et la nature du chemin ; les compteurs locaux
et le contexte interne de l'explorateur ne sont pas tous sérialisés, donc une
reprise n'est pas encore garantie identique à une exploration continue.
Avec `--state-dir`, les arrêts sur budget ou sur durée conservent également le
chemin actif à la prochaine frontière d'instruction.
La frontière du noyau est désormais vérifiée intégralement avant reprise et
écrite dans un fichier temporaire avant remplacement : une troncature ou un
échec d'écriture est signalé et la précédente frontière n'est pas remplacée.
La file courante ne devient toutefois durable qu'après la sauvegarde réussie ;
un arrêt brutal ou une erreur disque peut encore perdre les nouveaux états.
La carte du noyau sauvegarde aussi les sources de couverture par octet et les
restaure lors d'une reprise. Les anciennes cartes restent lisibles, mais leurs
sources antérieures ne peuvent pas être reconstituées ; une extension de sources
incomplète est signalée et ignorée.
Les pas accumulés localement sont publiés à la fin de chaque exploration,
y compris pour les courses courtes, avant la production des rapports.
Le ciblage du résidu examine toutes les plages plutôt que les 128 premières ;
une table candidate ne marque ses entrées qu'après validation d'au moins deux
éléments, et ne traverse pas une frontière physique de banque.
Le noyau GB prend en compte les entrées explicites `--entry banque:adresse`,
comme chemins forcés. Le balayage de pointeurs est coupé par défaut ; `DEEPEEL_GB_POINTER_SEEDS=N`
l'active (`--no-pointer-scan` le coupe sans désactiver ces entrées).
Les graines MBC5 sélectionnent aussi le neuvième bit de banque.
Le nombre de graines de pointeurs refusées par le plafond est indiqué dans le
rapport et le JSON (`seed_refused_cap`) ; `--unbounded` lève ce plafond.
La construction depuis zéro applique de nouveau le correctif TAS à la version
de m0boy dont le chemin RTC précède la lecture de la RAM écho.
Les exports JSON de résidu GB précisent les classes immédiatement avant et après
chaque plage (`bank-edge` à la frontière d'une banque), ainsi que le nombre de
plages omises lorsque la liste atteint son plafond `residual_omitted`.
`python3 tools/compare_residual.py avant.json apres.json` compare les plages
inconnues de deux rapports et donne les plages devenues classées ou inconnues.
Le résumé du noyau générique fournit aussi ces plages pour chaque plateforme :
les coordonnées découpent l'index physique de ROM par blocs de 16 Kio, sans
impliquer une banque matérielle. Les projections des moteurs peuvent différer.
Il refuse les listes tronquées ou incohérentes. Vérifier séparément l'identité
de la ROM et la compatibilité des réglages : l'outil ne les établit pas, et une
classification nouvelle peut être inférée sans être une exécution.
Pour rechercher des pistes d'adresses dans les zones inconnues, produire une
carte texte du noyau (`--core --map carte.map`), puis lancer
`python3 tools/residual_immediates.py jeu.gb carte.map`. L'outil cherche les
motifs SM83 `ld bc/de/hl,nn` dans les octets classés comme exécutés et énumère
les banques physiques dont l'offset correspondant est inconnu. La carte ne
prouve ni le début d'instruction ni la banque active : les résultats sont des
hypothèses, ne modifient pas la couverture et exigent une vérification. Le SHA-256
de la ROM analysée est rapporté ; l'identité de la ROM ayant produit la carte
doit être vérifiée séparément. `--limit` borne la sortie et le surplus est compté.
Avec `--summary resume.json` issu du même run, la recherche ne retient que les
sites observés comme débuts d'instruction par le noyau ; les débuts omis au-delà
du plafond du résumé sont indiqués. Les débuts antérieurs à cette instrumentation
peuvent manquer dans une session reprise. La banque reste hypothétique.
L'option `--split-immediates`, utilisable avec `--summary`, associe aussi deux
chargements immédiats observés vers les moitiés d'un même registre BC, DE ou HL,
séparés d'au plus huit octets dans une banque physique. Elle examine les deux
ordres et compte les candidats omis par `--limit`. Leur proximité ne prouve ni
leur ordre d'exécution, ni une dépendance entre eux : ils peuvent provenir de
chemins distincts ou avoir été écrasés entre les deux instructions.

Les plateformes de couverture utilisent par défaut un passage attract de
6 000 images, puis les phases jouées et à fourches. Quand un TAS fournit des
instantanés, les essais aléatoires en lancent dix par instantané pris toutes
les 600 images; chaque essai dure au moins 2 000 images et attend ensuite
2 000 images sans nouvelle découverte. Les essais restaurent aussi la RAM
cartouche et les origines de données. Ces réglages sont partagés par les
sessions GB et Z80 et peuvent être remplacés par plateforme. Pour les
plateformes Z80, `--map carte.png` utilise le même rendu que la GB : chaleur
des sessions, apports par méthode et preuves embarquées. Le rejeu d'un PNG par
`maprender` conserve ses preuves et sa chaleur ; une carte texte seule ne peut
pas les reconstituer. Les chunks `dpFi` conservent les premières découvertes
et `dpMt` leur résumé affiché. La sortie `nes explore --map carte.png` utilise aussi ce
rendu pour la PRG-ROM, avec chaleur jouée, origines et premières découvertes ;
`maprender --sys nes` conserve ces preuves lors du nouveau rendu. Les horloges
des workers NES étant indépendantes, une découverte présente dans plusieurs
workers conserve l'origine du worker principal. La PC Engine utilise le même
format pour `pce explore --map carte.png`, y compris après nouveau rendu d'une
ROM avec en-tête de copieur. Les autres plateformes restent à raccorder à ce
format partagé. La Mega Drive produit aussi ces preuves avec `md explore --map
carte.png` ; ses dates de première découverte sont celles du début de la
tranche d'exécution et ne donnent donc pas l'ordre des octets dans une tranche.

Évolution multi-systèmes : le registre de ports, le désassemblage et les
premières explorations Z80/Sega sont décrits dans [Z80.fr.md](Z80.fr.md).
Ils utilisent des machines et rapports séparés ; la limite ROM `$8000` de
la GB ne s'applique pas aux fenêtres ROM Sega `$8000-$BFFF`.
Les rapports Z80 suivent aussi les origines à travers registres, pile et
RAM, distinguent WRAM/SRAM/VRAM/CRAM et les validations du latch de palette GG.
Les sondes de pads, Start, Pause/NMI et Reset SMS ont une seconde phase et
un budget explicite `--input-total` ; les plafonds du passage initial sont conservés.
La fermeture statique Z80 ajoute une classe `code-static`, distincte des
exécutions, avec vues de banques observées et saturations rapportées.
La classe Z80 `data-static` conserve les consultations ROM de l’analyse sans
les compter comme lectures machine ; `--evidence` exporte les preuves
superposées par octet en complément de la carte à classe principale.
Les constantes HL/IX/IY permettent aussi de résoudre des sauts indirects
statiques, sans contourner les barrières de mapping ni compter une exécution.
Leurs adresses d’écriture connues affinent aussi les barrières de banques et
les invalidations de pile, avec déplacements signés et miroirs propres au profil.
Les lectures d’octets ROM à adresse connue et les INC/DEC 16 bits permettent
aussi de reconstruire des cibles depuis une table, sans supposer de valeur RAM.
Un affinement BC/DE et des blocs utilise le budget restant des cibles, avec
contextes séparés et saturations rapportées, pour conserver les preuves antérieures.
Le pont Sega distingue les gates cartouche/RAM/entrées du contrôle mémoire ;
les changements de visibilité sont consignés dans la timeline bornée de banques.
Le choix Z80 `--mapper auto|sega|codemasters|korean150` est désormais explicite
pour SMS/GG ; le rapport indique le mapper retenu et son mode de sélection.
Un journal Z80 `memory control writes` conserve aussi les valeurs avant/après,
les bits actifs du profil et le caractère naturel/forcé, avec surplus compté,
même si l’écriture ne change aucune visibilité ROM/RAM.
Les commandes VDP indirectes et prises effectives INT/NMI ont aussi leurs
compteurs et journaux bornés, distincts des simples accès ports et fourches.
Le registre et le premier pont MSX1 isolé sont décrits dans [MSX.fr.md](MSX.fr.md) ;
leur exploration dynamique produit désormais rapports et cartes, avec slots,
BIOS, AY, entrées et IRQ. La fermeture statique MSX utilise les vues de
slots et de banques observées, avec preuves de pile limitées à la RAM visible.
Les accès internes du BIOS MSX simulé sont instrumentés au build et comparés
à la version non instrumentée.

## Registre matériel

`src/platform/gb/gb_plat.c` porte la table complète (`deepeel regs gb` pour
la lister) : 69 entrées — les fenêtres de mapper (RAMG, ROMB0, ROMB1, RAMB,
MODE), les registres système/audio/vidéo (P1, SB/SC, DIV/TIMA/TMA/TAC, IF,
NR10…NR52 + WAVE, LCDC…WX, DMA), les registres CGB (KEY1, VBK, BOOTROM,
HDMA1-5, RP, BCPS/BCPD, OCPS/OCPD, OPRI, SVBK, FF72-77) et IE. Chaque entrée
porte sa catégorie, son sens lecture/écriture et ses **implications de
mapping** (`bank-lo`, `bank-hi`, `ram-bank`, `ramg`, `mode`, `dma`, `hdma`,
`irq`, `event`, `window`, `modelled`).

Les IRQ (VBlank $40, LCDSTAT $48, Timer $50, Serial $58, Joypad $60) ont
leur vecteur et leur bit IE/IF ; les points d'entrée graine l'reset $100,
les 8 RST et les 5 IRQ (un vecteur en padding n'est pas semé). Le balayage
de pointeurs sème toute valeur ROM plausible ; une cible `$4000+` **encadrée
de deux autres mots de la fenêtre `$4000`** est traitée comme entrée de
table de dispatch : **toutes les banques commutables en sont semées** (la
banque visée par un pointeur banqué est indémontrable statiquement), un mot
isolé reste semé en banque 1. Plafond `--seed-cap`, dédup par index ROM.

## Machine embarquée (0.3.0)

La machine n'est plus approximée : deepeel embarque la **runtime GB de
m0boy** (`targets/meta/runtime/gbl_*`, dépendance `M0BOY_DIR`) —
l'interpréteur dont le run_hash/image_hash/audio_hash est tenu par la suite
m0boy. Le registre matériel ci-dessus reste la grille de lecture
(`deepeel regs gb`) ; l'exécution, le PPU (rendu par ligne, 160×144
récupéré pour le GUI et les snapshots), l'APU, le timer et le joypad
matériels sont ceux de m0boy.

- **Variantes** : `GBL_MBC`/`GBL_ERAM_SIZE` sont compile-time — le build
  compile 18 variantes MBC×RAM (0:0 ; 1:0/0x800/0x2000/0x8000 ; 2:0x200 ;
  3:0..0x20000 ; 5:0..0x20000) et `dp_mach_pick_variant` choisit d'après l'en-tête.
- **Threads = instances** : la runtime vit dans des statics ; chaque worker
  reçoit une copie des symboles préfixée par `objcopy --redefine-syms`
  (18 instances, `DP_MACHINES`). Les hooks (`trace`, lectures/écritures
  CPU interposées par `-Dgbl_rd/-Dgbl_wr`, vblank, lignes PPU) sont
  re-câblés par instance vers le moteur.
- **États** : une image d'état (`gbl_state_io`, ~17 Kio + RAM cartouche) se
  sauve/charge à frontière d'instruction ; fourche = sauver, retourner le
  drapeau Z/C (ou vider IF) dans la copie, restituer. Les banques de boot :
  MBC1-3 démarrent en banque 1, **MBC5 démarre en banque 0** (légal).
- **Garde-fous** : HALT que rien ne réveille (8 frames sans instruction) et
  glissade dans du padding (4096 pas) coupent la machine par `longjmp`.

## Modélisation (ce que deepeel ajoute par-dessus)

- **Interposition** : chaque lecture CPU (IO y compris) et chaque écriture
  (mapper, VRAM, OAM, IO) passe par un hook deepeel avant/autour de
  l'effet machine — c'est de là viennent la carte data, les stats de
  registres, les événements de banque et les canaux de copie.
- **OAM DMA** : l'écriture à $FF46 (canal 1) produit l'enregistrement
  `rom -> oam` 160 octets comme le ferait la console.
- **Interrupteurs** : à chaque conditionnel l'autre issue est engendrée en
  retournant le drapeau testé (Z via `gbr.zr`, C via `gbr.cf`) ; aux points
  IME && IE & IF, un fork « l'IRQ ne part pas » complète la dispatch
  naturelle que la machine fait elle-même.
- **Touches** : deux sondes couvrent la manette — les presses quand l'IRQ
  joypad est armée (le press lève IF bit 4, comportement console) et les
  lectures directes de `$FF00` en polling (`ldh a,($00)` / `ld a,(C)` avec
  C=$00 — l'adresse effective est `$FF00+C`) : chaque touche pressée devient une variante forcée dont seule
  la valeur lue diffère (l'IRQ du press est effacée de la variante).
  `--no-key-fork` / `--no-p1-fork` pour désactiver ; compteur `forks_p1`.
- **Budgets en cascade** (portage z80) : les phases de re-semis (cibles JP HL
  puis chaque tour de fermeture) partagent un total de graines (2×
  `--seed-cap`) : chaque phase dépense le solde laissé par les précédentes au
  lieu d'un budget plat par phase ; un semis refusé faute de solde est compté
  (`seeds_refused_budget`) et reporté au tour suivant.
- **Provenance statique** : passe sans machine qui suit HL (et A) octet par
  octet sur les runs droits — chargements immédiats, mots ROM à adresse
  absolue, `INC/DEC HL` exacts, `ld h/l,a`, et les tables parcourues pointeur
  en main (`ld a,(hl); inc hl; ld h,(hl); ld l,a; jp hl`). Un `jp hl` à HL
  entièrement connu prouve sa cible (`code statique`, la fermeture l'étend) ;
  une lecture ROM à adresse entièrement connue prouve la donnée
  (`donnée statique`, nouvelle classe de carte). Preuve partielle (octet haut
  inconnu, fenêtre $4000 sans banque prouvée) = rien n'est prouvé, compté
  (`prov_partial`) ; caps de pas/d'états comptés (`prov_sat`).
- **Évictions** : dédup exact d'état (hash d'image hors cycle), éviction
  « même contexte » par section, budgets (pas/chemin, pas global, sites de
  fork, arrière-branches), tout compté dans le rapport.

## Limites (documentées, pas cachées)

- **Registres événementiels** : la machine est celle de m0boy (PPU, APU et
  timer réels) ; les fourches de valeur (0.249.48) couvrent LY, STAT, DIV,
  TIMA, SC et SB, mais une boucle d'attente non fourchée sort au rythme de la
  machine concrète, pas sur chaque valeur possible. Les handlers d'IRQ sont atteints
  par les graines de vecteurs (semées comme forcées depuis J0) et les forks
  d'IRQ.
- **RAM initiale à zéro**, registres au reset DMG ($01B0…) — l'exploration
  est déterministe ; deux exécutions donnent la même carte.
- **CGB en cours de validation** : le runtime peut utiliser les banques VRAM
  et WRAM et les transferts HDMA ; voir l'état des travaux en tête de page.
  La couverture du matériel et la conservation des états restent à vérifier.
- RTC MBC3 : sélecteur journalisé, horloge non simulée.
- L'exploration est un superset du jeu réel : les chemins forcés explorent
  des cas qu'aucune partie ne produit (c'est le but — la nécessité par
  section les sépare dans les verdicts).

## Observations sur ROMs réelles (machine de l'outil, pas du matériel)

- Super Mario Land (MBC1, 4 banques) : 1 209 sections, banque 0 : 8 795
  octets de code (681 au flux naturel), banques 1-3 explorées via les
  changements de banque ; 6,3 s pour 30 M pas.
- Pokémon Yellow (MBC5, 64 banques) : 1 257 sections, 8 banques touchées,
  5,5 s pour 20 M pas.

Les compteurs de saturation (file, budgets, cuts) sont dans le rapport —
une exploration réelle à budget par défaut en affiche : ce sont les pertes
conscientes de l'exploration, pas des erreurs.

## Sessions jouées (`explore --play`)

Le moteur de fourches explore tout ; les sessions jouent le jeu. N workers
POSIX (défaut 10, `--sessions`, borné au nombre d'instances), chacun sa
machine instance + son contexte d'enregistrement partageant les cartes :


Le moteur de fourches explore tout ; les sessions jouent le jeu. N workers
POSIX (défaut 10, `--sessions`), chacun sa machine (la SRAM cartouche vit
dans la machine, snapshotée avec elle) :

- **inputs uniformes** (défaut) : une touche tirée uniformément parmi les 8,
  tenue 1..`--uniform-hold` frames (64) puis re-tirage — aucun biais « appuis
  attendus » ; `--inputs m0x` rend le générateur pondéré historique ;
  `--input f` rejoue un script m0boy (held-named) ; `--fixed mask` (tests).
- **TAS** : `--tas f` charge un movie tool-assisté — `.bk2` BizHawk (zip
  pouvant être imbriqué, `Input Log.txt` avec LogKey), `.vmv` VBA (binaire
  `VBM\x1a` ou en-tête texte), ou un log extrait — un worker par fichier,
  rejoué frame par frame depuis la mise sous tension (les films ancrés sur
  savestate sont signalés : le replay est un effort, pas du frame-exact) ;
  à la fin du film le worker passe en jeu aléatoire. **Le TAS est
  prioritaire** : pendant le replay aucun budget ne coupe le worker — ni
  `--frames`, ni la stagnation, ni la rotation des segments (l'index du film
  et l'état machine restent en pas l'un avec l'autre) — le film couvre un
  gameplay complet et est joué jusqu'au bout ; l'état de fin de film rejoint
  le pool au segment suivant. Validé bit à bit sur les TAS Super Mario Land
  de tasvideos (43 755 et 43 986 frames).
- **segments** : 480 + rand(1920) frames comme m0x ; 1 segment sur 8
  redémarre power-on, sinon le checkpoint **le moins choisi** du pool (48,
  jamais le slot 0) ; fin de segment sur stagnation, impasse HALT, crash
  (opcode indéfini) ou glissade dans du padding (voir plus bas).
- **scheduler d'époques** (`--epoch`, défaut 480 frames) : crédit = nouveaux
  octets exec + data + copies + registres + banques (premier basculement
  exact via atomiques) ; le thread principal draine la boîte à graines des
  sessions vers le fourcheur et avance le fourcheur pendant que les workers
  attendent (bounded par `--fork-paths`, défaut 200, 0 = coupé) ; sessions
  stagnantes re-semées depuis le meilleur crédité.
- **persistance** : `--state-dir D` écrit le pool (`pool.bin` v3, snapshots
  TAS compris) et les snapshots toutes les `--save-epochs` époques (et à
  l'arrêt, SIGINT y compris) ; `--resume` recharge et continue. Un run
  coupé/repris est identique au run continu au sein de la session rejouée
  (testé).
- **arrêt** : `--frames` (budget), `--stagnation F` frames sans découverte,
  `--until-static` (carte statique entièrement expliquée), `--mem-cap MB`,
  `--tas-solo` (fin des films), SIGINT gracieux ;
  l'arrêt des sessions enchaîne **obligatoirement** la phase de recherche
  totale (DFS sur la frontière commune, ci-dessous).

## Arbre commun et recherche totale (0.3.0)

`src/explore/tree.c` : tout chemin — graine, fourche branche/IRQ, dépôt de
session — est un **choix** relié à son parent (la frontière EST la file du
fourcheur ; chaque état en file porte son id de choix). À la fin d'un
chemin, le choix se ferme avec une issue : `done`, `merged` (HALT ou N pas
sans aucune première découverte — retombe sur du connu sans issue, le cas
gameover), `dead` (opcode indéfini exécuté), `reset` (exécution revenue à
$0100), `budget`, `capped`, `nonsense` (évidence de non-sens, voir plus
bas). `tree.bin` (`--state-dir`) persiste les choix,
`--resume` les recharge. Après les sessions, le run enchaîne la **recherche
totale** : DFS (`--dfs` activé pour cette phase) jusqu'à frontière vide et
choix tous clos, dans les limites des budgets — rapport : profondeur max,
ouverts/fermés par issue. Sur Super Mario Land avec un TAS : 6 277 choix,
profondeur 8, 341 merged, 28 dead, 1 674 budget, 148 capped au mur des 20 M
pas globaux (observations outil, pas mesures matérielles).

### Padding

Une exécution qui **glisse** dans une plombée statique (runs 8+ de 00/FF,
`DP_SF_PAD`) est un retour sauvage (RETI sur pile vide...) : les octets de
padding ne sont **jamais** marqués code, et la glissade est coupée après
quelques pas de suite (sessions) ou bornée (fourcheur, qui doit atteindre le
code derrière la plombée). Un pas isolé sur un octet plombé (le NOP du boot,
un vecteur) reste légal.

### Mode humain

`--human [slot]` (ou `H` dans la GUI) prend une lane : le pad/clavier la
joue, l'outil surveille le crédit et **sauve chaque avancée** comme snapshot
PNG (écran 160×144 + machine complète en chunk `tEXt` `deepeel_snapshot`,
style cartouche PICO-8 — un seul fichier, visible et rechargeable avec
`--from-png f` ou `dp_play_load_png`). Les découvertes humaines alimentent
le pool et le fourcheur comme celles des sessions.

### Export jouable (build pc de m0boy)

`--export-playable <projet_pc>` écrit le checkpoint choisi (le plus
productif du pool, `--export-slot N` pour un autre, le slot déposé par
`--from-png` sinon) en **slot 0** du `<SD>.STA` du projet pc, au format
de `m0_state.cpp` (en-tête `GBLSTATE`, tag de format = FNV de la version
du générateur et de la taille d'état, checksum FNV, écriture de l'en-tête
en dernier). Les constantes sont lues dans le `gbl_config.h` du projet —
pas de seconde copie des décisions du générateur — et le `.SAV` batterie
est écrit avec (l'état porte lui-même la RAM cartouche). Le firmware pc
propose ensuite le slot au menu (Etat → Charger l'etat) et `M0_STATE=0`
boote directement dessus. Testé bout en bout sur Super Mario Land :
slot accepté par le magasin d'états du firmware, écran différent avec et
sans `M0_STATE`.

### Éviction du non-sens

Un chemin du fourcheur qui prouve son non-sens est coupé sur place et ses
octets ne deviennent jamais de l'évidence de code — l'issue `nonsense`
ferme le choix, la raison est comptée au rapport (`nonsense evictions`):
exécution dans l'echo RAM ou l'OAM (`echo/OAM`), exécution dans des octets
prouvés `verbatim` en data par le suivi de copies et jamais exécutés du
flot naturel (`verbatim data`), `RET` avec un pointeur de pile hors
WRAM/HRAM (`incoherent stack`). Fixtures `fix_nsecho`, `fix_nsdata` (le
saut dans la data vit sur l'issue non prise d'un conditionnel, la preuve
verbatim n'existant qu'à la fin du chemin qui copie), `fix_nsstack`.

### Déterminisme

Perdu entre threads (l'entrelacement dépend de l'ordonnanceur) ; par contre
chaque session reste rejouable individuellement (graine ou script), et un
run à masques fixes + `--fork-paths 0` est reproductible.

## Preuve statique de fin d'exploration (0.443.0)

La fermeture en cours d'exploration s'arrête sur tout octet déjà connu, y compris
un octet seulement exécuté sur un chemin forcé ; et la dernière passe d'une
campagne n'a que les drapeaux fusionnés. Une passe finale du noyau (toutes les
ISA, coupée par `--no-closure`) repart donc de la carte : chaque transfert direct
exécuté naturellement prouve son autre côté (la cible, la suite d'un
conditionnel), parcouru jusqu'à un retour, un saut calculé, un opcode illégal,
une donnée lue ou du code exécuté. Les octets atteints, forcés compris, passent en
« statique prouvé ». Rapport : `static proof from executed transfers`.

Une cible n'est suivie que si son octet ROM est certain :

- branchement relatif dans sa page de 8 Kio : toutes les ISA ;
- saut ou appel absolu : seulement quand le mapping est fixe (banques GB, ROM
  linéaire). Depuis la banque 0, une cible `$4000-$7FFF` est ignorée s'il y a
  plus de deux banques. NES, PCE, SMS/GG/MSX et WonderSwan ne suivent pas les
  absolus : il faudrait journaliser la fenêtre d'exécution de chaque page ;
- suite d'un appel : seulement si l'exécution naturelle a vu cet appelé revenir
  (données placées après un `call`/`rst` sinon).

Tables après un répartiteur (0.443.1, GB) : un appelé que l'exécution n'a jamais
vu revenir, et dont un des mots écrits après l'appel a été exécuté, est un
répartiteur (`rst $00` puis `dw` sur Zelda DX). Chaque appel exécuté ou prouvé
vers lui prouve les entrées de sa table. Sur la même couverture Zelda DX, la
passe monte à 24 538 octets, dont 18 117 vus seulement forcés (99,6 % de code
selon le désassemblage). Les tables seulement lues comme données ne sont pas
suivies : un essai hors noyau tombait à 86 % de code.

Tables derrière un `jp hl` (0.443.2) : à chaque saut calculé exécuté sur un
chemin naturel, le noyau note les deux octets de la ROM, parmi les dernières
lectures, qui contenaient l'adresse atteinte (section `JPT1` de `coverage.bin`,
cumulée d'une exploration à l'autre). La passe de preuve réunit les entrées
distantes de 16 octets au plus en une table, puis prouve les mots intermédiaires
et les mots voisins dont la cible reste à 256 octets des cibles réellement
atteintes. La relève est faite sur toutes les machines à pointeurs de 16 bits ;
la preuve ne l'exploite que sur GB, où la banque d'un mot se déduit de celle de
la table (les autres plateformes restent à faire). Observation de l'outil sur
Zelda DX, entrées relevées en rejouant deux films : 796 entrées, 1 080 octets
prouvés de plus (25 618 au total) ; les octets nouvellement prouvés par la passe
sont du code à 99,7 % selon le désassemblage.

Copies DMA de nouveau observées (0.443.3) : le runtime m0boy de la branche CGB
avait perdu les crochets de copie ; OAM DMA, GDMA et HDMA n'étaient plus
consignés (provenance ROM → VRAM / OAM absente des couvertures produites entre
temps). Le correctif `cmake/m0boy-tas-compat.patch` les rétablit, avec la
lecture des registres `$FF56` et `$FF72`–`$FF75` et l'arrêt d'un transfert en fin
de VRAM. Le film Cristal de 604 876 trames se rejoue toujours en entier.

Limite connue : un conditionnel toujours vrai (ou toujours faux) peut précéder des
données. Observation de l'outil sur Zelda DX (campagne existante, comparée au
désassemblage communautaire `azle`) : 15 524 octets prouvés, dont 12 460 vus
seulement sur des chemins forcés ; le désassemblage appelle code 99,6 % de ces
derniers. Le reste du forcé (12 % de code selon la même référence) n'est pas
atteignable par des transferts fixes depuis le code exécuté.

Observation plus rapide (0.444.0) : en mode `--observe`, les sondes
d'événements, les rejeux d'index et l'apprentissage du hasard ne construisaient
que des états forcés aussitôt jetés ; ils sont coupés. La PCE lit désormais les
octets d'instruction par bloc. Observations de l'outil sur Bonk 3, rejeu d'un
film pendant 60 s : 4,6 millions de pas par seconde avant (build guidé par profil
entraîné sur GB seul), 7,2 après sans profil, 11,6 avec profil ; couverture
identique octet pour octet sur un rejeu borné. `cmake/pgo.cmake` accepte
plusieurs ROMs (`-DROM="a.gbc;b.pce"`) et lance pour chacune la commande de sa
machine, avec des passes bornées en temps. Campagne de 10 minutes sur Bonk 3 :
79,6 % « connu sans suspects » (62,9 % à la précédente, dont les films
n'allaient pas au bout).

## Fermeture statique et élagage (0.4.0)

La machine prouve le code en l'exécutant ; ses garde-fous (budget par chemin,
mur global, plafonds de forks, file) laissent du flux direct non visité.
`src/explore/closure.c` suit ce flux sans machine : depuis chaque instruction
exécutée, fall-through, cibles JR/JP/CALL/RST et les deux côtés de chaque
conditionnel. Ce qui est atteint ainsi est marqué `DP_XF_STATIC` — jamais
confondu avec `natural`/`forced`. Le rapport dit « static closure : … octets
atteints par flux direct seul ».

- Arrêts : opcode indéfini, padding, table de pointeurs, données prouvées
  verbatim. Comptés (`stopped by data/padding`, `by undefined opcodes`).
- Une arête de banque 0 vers `$4000+` n'est résolue que par les banques
  observées dans la section (ou la banque de boot) ; sinon elle est comptée
  `unresolved` et **toutes les vues banque de la cible sont semées** comme
  graines spéculatives (borné : sites × banques, plafond `--seed-cap`, compteur
  `bank candidates seeded`). Les `JP HL` observés sont listés avec leurs cibles
  (jusqu'à 8 par site, débordement compté) ; **après les phases de couverture,
  chaque cible observée sans exécution est semée à son tour** (phase
  `indirect-search`, compteur `JP HL targets seeded`).
- Une graine refusée par la file pleine n'est plus perdue : elle est
  re-proposée au tour suivant (les compteurs `seeds:` ne comptent que les
  graines réellement acceptées). Les graines de fermeture, les cibles
  indirectes et les snapshots TAS passent par une **boîte d'arrivée
  prioritaire** servie avant la file de travail — dans un régime saturé (chaque
  chemin forké en produit d'autres), les graines tardives n'y meurent plus de
  faim ; elles **contournent l'éviction par contexte** (sonde délibérée, peu
  nombreuses, plafonnées).
- Boucle `--closure-rounds N` (défaut 12) : fermeture → graines (les entrées non
  exécutées, plus les vues banque ambiguës) → recherche totale → fermeture…
  jusqu'à ce qu'un tour ne sème rien. Plafond de graines `--seed-cap`, rejets
  comptés (`dropped`).
- Export `.cov` : octets statiques = début d'instruction seul, drapeau 4
  (spéculatif), +2 si entrée, compte 0. Jamais le drapeau 1.
- Élagage : un site conditionnel dont les deux côtés ont déjà été exécutés ne
  reçoit plus que `--covered-keep` forks (défaut 2) ; `--no-covered-prune`
  rétablit l'ancien comportement. Compteur `forks pruned`. Les forks de touches
  sont limités à un tour par site une fois le gestionnaire joypad (`$60`) vu.
- Le mur global compte les pas du seul explorateur à forks : les pas des
  sessions jouées ne l'épuisent plus. Chaque tour de fermeture a son mur.
- TAS : pendant le replay, l'état de la machine est capturé en **snapshot
  PNG** (écran + machine complet, comme les snapshots humains) à intervalle
  `max(tas_ckpt_frames, tas_ckpt_secs×60)` — par défaut `max(frames du film /
  4096, 10 s × 60)` — au plus `--tas-ckpt-max` (défaut 4096) par film.
  Ces « shoots » ne nourrissent **pas** l'exploration pendant le jeu : une
  fois les films joués en entier et toute la couverture drainée (phase 3),
  ils sont semés chacun dans le fourcheur et une passe d'exploration
  supplémentaire leur est consacrée (phase 4, époques `tas-shoots` /
  `tas-shoots-search` du journal des découvertes). `--tas-ckpt-live` rétablit
  l'ancien dépôt direct dans la boîte de graines pendant le replay.
  `--tas-ckpt N` force l'intervalle en frames, `--tas-ckpt-secs 0` coupe.
- **TAS solo** : `--tas-solo` — seuls les workers TAS tournent (un par film,
  pas de foule aléatoire/attract) et le jeu s'arrête à la fin des films :
  le replay en mode single, ses snapshots conservés, puis les phases de
  couverture et l'exploration des shoots. Combiné à `--mem-cap MB` (RSS
  plafonné — la seule condition qui passe devant la priorité TAS) et
  `--resume`, un long run se mène par segments : au plafond, arrêt
  gracieux avec rapports, reprise là où il s'était arrêté.
- **reprise TAS** : `pool.bin` (v3) conserve aussi les records de snapshots
  TAS ; `--resume` relance chaque film là où s'est arrêté son dernier
  snapshot (au plus 1 intervalle de jeu perdu), pas depuis la mise sous
  tension.
- Un opcode indéfini n'est plus consigné qu'une fois par site.

Observations de l'outil (machine concrète, RAM à zéro), sans jeu, avant → après :
Super Mario Land 14 062 → 20 551 octets de code, Mystic Quest 19 341 → 28 575.
Ce sont des comptes de l'outil, statiques inclus, pas des mesures de matériel.
Aucun fichier TAS n'était disponible : le chemin TAS n'est couvert que par
les tests synthétiques.

## Données prouvées et pont .cov

Une copie ROM→VRAM dont les octets lus hachent exactement comme les octets
écrits (mêmes longueurs) est **verbatim** (`DP_DF_VERBATIM`, canaux OAM
DMA/HDMA toujours) : la source est de la donnée, pas du code. Le `.cov`
l'exporte avec le flag 8 (`1=exec, 2=entry, 4=speculative, 8=data`), jamais
sur une ligne aussi exécutée au flux naturel ; l'exécution purement
spéculative du fourcheur ne contredit pas la preuve de copie. Côté m0boy,
`Generator::load_coverage` saute le décodage des lignes flag 8 non exécutées
: le convertisseur ne compile plus les tuiles/tableaux copiés « au cas où ».
`--romdata f` écrit le profil de lectures ROM (pages de 256 octets, format
`romdata-*.prof`) pour peser la résidence flash/streaming. Depuis 0.553.0 il
est de nouveau produit, par le noyau, sur toutes les plateformes : il compte
les lectures de données des chemins naturels de l'exécution courante (pas les
balayages de somme de contrôle ; les compteurs ne sont pas repris par
`--resume`). `--evidence f` écrit de même toutes les preuves de chaque octet,
par plages : `début fin drapeaux sources probable classe-inférée`.

## Memory map `.map` et `.map.png` (0.5.0)

Le but de l'outil est une memory map couvrant **100 % de la ROM** : chaque
octet reçoit exactement une classe. Les rapports donnent connu / inconnu,
code / data / padding.

- Classes observées : `code-natural` (exécuté en jeu), `code-forced`
  (chemin forcé), `code-static` (fermeture statique), `data-copied` (copié
  ROM→VRAM/WRAM ou verbatim), `data-read` (lu), `table` (pointeurs
  statiques), `padding`.
- Classes **déduites** (toujours étiquetées) : `inferred-code` (≤ 3 octets
  entre deux codes), `inferred-data` (≤ 1024 octets entre deux data),
  `inferred-padding` (≥ 4 octets ne contenant que du 00/FF, mélangés). Jamais
  à travers une banque.
- Le balayage statique marque un run de padding **en entier** dès le seuil de
  8 octets (la tête du run n'est plus laissée de côté).
- La ligne `residual unknown` du rapport liste les plages que rien n'a pu
  observer ni déduire, les plus grandes d'abord — la frontière honnête de la
  carte.
- « Connu » inclut donc les octets déduits ; la part déduite est rapportée à part.
- `deepeel maprender ROM in.map out.png` re-rend une couverture depuis un
  `.map` sauvegardé ; pour les cartes z80 (offsets physiques de 16 Kio) :
  `--z80` réécrit les plages en vues fenêtrées, et `--sys sms|gg|msx`
  + `--title nom` rendent la couverture d'une ROM non GB sans re-scan.
- `deepeel explore ROM --map x.map` écrit le texte (`banque début fin classe`,
  fin incluse, adresses vues du CPU) ; tout autre chemin écrit l'image PNG
  (défaut depuis 0.26.0, voir plus bas : 1 pixel par octet, panneau de
  chaleur, chunks zTXt compressés). Rouge = inconnu, bleus = code,
  verts = data, ocre = table, gris = padding. Elle **embarque le `.map`
  complet** (chunk `deepeel_map`, comme une cartouche PICO-8) et les
  paramètres de la conversion (chunk `deepeel_meta` : version, ROM,
  config, résultat) ; sous la grille, une légende dessinée : nom interne de
  la ROM (repli : nom de fichier), couverture globale, signature du
  convertisseur, puis chaque classe présente en deux colonnes justifiées —
  pastille carrée de sa couleur à côté du texte, police 8-bit 5×7 (accents
  é/è/ê/à dessinés dans les rangées libres des glyphes), deux colonnes
  seulement quand l'image est assez large. `deepeel mapx x.map.png x.map`
  extrait le `.map` à l'identique (`--chunk NOM` pour un autre chunk).
- `--html f` : page web autonome (carrés par banque, légende, tableau des
  classes, journal de découverte : temps, source, crédit, octets connus).
  Le rapport texte affiche aussi les 40 dernières entrées du journal.
- `deepeel tasfetch ROM.gb DIR [--game-id N] [--max N] [--list]`
  télécharge **tous** les films TASVideos du jeu : la Subs-List du jeu
  (`Subs-List?GameId=N`, toutes les soumissions quel que soit le statut —
  publiées, rejetées, annulées, playground), plus les publications ; reprise
  sur 503. `--tas` accepte jusqu'à 1024 fichiers, tous rejoués en entier.
- Saturation : les débordements de file de la recherche sont rapportés
  (« queue overflows »), jamais silencieux.
- Ces nombres sont des observations de l'outil (machine concrète, RAM à
  zéro, registres événementiels statiques), pas des mesures de matériel.

### File adaptative et murs de ressource (0.9.0)

- La file de travail pleine **double** au lieu de jeter des chemins entiers :
  croissance ×2 jusqu'au plafond `--queue-max` (défaut 4× la taille `--queue`),
  arrêtée par le mur `--mem-cap` (RSS sondé via `/proc`, le même mur que les
  sessions). Chaque croissance est comptée (`queue growths` dans la ligne
  `budgets:` du rapport) ; au plafond, les pertes repassent dans
  « queue overflows ». La boîte prioritaire reste bornée par `--seed-cap`.
- `--time-limit SEC` : mur horloce de la phase de jeu, arrêt **gracieux**
  (pool sauvegardé, `--resume` reprend). C'est un mur de campagne : il
  l'emporte même sur la priorité TAS — un scan est borné sans surveillance.
- **Spool disque des branches** (dès qu'un `--state-dir` est fourni) : les
  états que la file RAM ne peut pas tenir (queue pleine au plafond
  `--queue-max` ou au mur `--mem-cap`) sont écrits dans
  `<state-dir>/spool.bin` au lieu d'être jetés — `spool: N written, M read
  back, K refused` dans la ligne budgets, un refus réel n'est plus jamais
  silencieux. `dp_explore_step` réalimente la file depuis le spool dès qu'un
  slot se libère. Un arrêt (SIGINT, mur horloge, mur mémoire) **vide la file
  restante dans le spool** avant de sortir : `--resume` relit le spool tel
  quel et l'exploration reprend exactement là où elle s'était arrêtée,
  y compris après un kill d'urgence (seuls les enregistrements entiers sont
  relus). Le dedup d'états exacts persiste à côté (`<state-dir>/exact.bin`) —
  sans lui, un run repris ré-explorerait tout le spool depuis zéro. Plafond
  disque `--spool-cap-mb` (défaut 4096) ; l'arbre marque les choix spoolés
  (`issue "spooled"`).
- **Anatomie du résidu** : après la carte, chaque plage inconnue reçoit un
  verdict mécanique d'après la classe de ses deux bords — `code-code`
  (dispatch que la closure n'a jamais résolu), `code-data` (bord mixte,
  jamais inféré par conception), `data-data` (donnée qu'aucune route n'a
  lue), `padding-fringe`, `edge-code`/`edge-data`/`bank` (bord de banque).
  Le rapport texte la résume (`residual anatomy:`) et le summary JSON porte
  le champ `mech` sur chaque plage résiduelle : la feuille de route vers
  100 % est désormais produite par l'outil lui-même.
- **Garde-fou de la frange de remplissage** (0.251.1) : une plage remplie
  de 00/FF adjacente à du remplissage n'est inférée `inferred-padding` que
  si aucun pointeur plausible ne vise à l'intérieur (mot de 2 octets posé
  sur du code ou une table, forme bare et forme banque:adresse) ; les
  refus sont comptés (`padding fringe: N filler run(s) not inferred` dans
  le texte, `pad_fringe_refused` dans le JSON). Mesure sur l'état gelé
  Zelda (reprise + fermeture seule, 19 s de banc rapide) : 4 plages
  refusées, 32 octets basculent d'`inferred-padding` vers l'inférence
  data, le résidu est inchangé — le garde-fou protège, il ne regress rien.
  Le restant « padding-fringe » de Zelda (9658 octets) est de la donnée
  clairsemée (tilemaps 00-04, plans graphiques) que le run de référence
  8 h30 a lue comme donnée : l'inférer padding serait un faux positif de
  classe — limite documentée, la règle est saturée.
- **Preuve de dispatch stride-3** (0.251.2) : la table d'opérandes d'un
  `jp hl` exécuté peut être au pas 3 (adresse + octet de banque par entrée,
  l'idiome multi-banques) — chaque entrée nomme sa propre banque, la cible
  est marquée dans la vue `banque*0x4000 + (adresse & 0x3FFF)`, y compris
  pour une adresse basse (< $4000) d'une autre banque. L'acceptation d'une
  cible non encore exécutée est renforcée : elle doit décoder, sans opcode
  indéfini, jusqu'à un transfert (ret/jr/jp/rst/call/halt) dans une fenêtre
  de 48 instructions ; les octets d'une table validée sont prouvés données.
  Fixture `dispatch3` (table stride-3, entrée prise en banque 1, la
  fermeture S4 est appelée explicitement par le harnais). Mesure Zelda
  (banc rapide 19 s) : résidu inchangé (11787 octets, même anatomie) — les
  21 plages code-code n'y sont pas des tables S4 ; 8 tables validées contre
  16 sous l'ancien critère (« premier octet légal » suffisait) : les 8
  perdues avaient des cibles qui ne décodent pas jusqu'à un transfert, des
  racines statiques douteuses que la preuve renforcée refuse.
- **Ciblage des plages résiduelles** (0.251.3) : nouveau module
  `src/explore/residual.c`, appelé à chaque round de fermeture. Les plages
  résiduelles de classe dispatch (`code-code`, `edge-code`, et
  `padding-fringe` dont le bord gauche est du code) sont traitées une à une
  (ensemble `tried` persistant entre rounds, échec marqué, jamais de
  re-boucle) : le prédécesseur — le `jp hl` exécuté le plus proche derrière
  la plage, même banque, fenêtre de 2 Ko — voit sa table d'opérandes
  re-prouvée avec l'acceptation renforcée (pas 2/3, cible doit décoder
  jusqu'à un transfert) ; une table validée marque ses entrées et prouve ses
  octets données. Une plage qui commence juste après un transfert
  inconditionnel exécuté (ret/reti/jp/jr — le `jp hl` non prouvé refuse la
  plage comme table d'opérandes présumée) reçoit une graine froide forcée :
  la machine en dispose. Les plages refusées sont comptées
  (`residual_targets` / `residual_seeded` / `residual_static` /
  `residual_refused` dans le JSON, ligne `residual targeting:` dans le
  texte). Mesure Zelda (banc rapide sur l'état gelé) : 64 plages
  dispatch essayées, 16 entrées forcées semées, 5 refusées — le résidu passe
  de 11787 à 11408 octets (932 → 909 plages) dès les rounds statiques ; le
  reste du gain attendu vient de l'exploration qui consomme les graines.
- **Recherche arrière depuis les états sauvegardés** (0.251.4) : chaque
  instantané TAS porte désormais la banque ROM où tournait le PC à la
  capture — dans le nom du fichier (`tasNN-bB-fF.png`, l'index
  banque→états sur disque, visible par nom) et dans les enregistrements du
  pool (format `pool.bin` v4 ; les fichiers v3 ne reprennent plus — la
  reprise repart proprement de zéro). La phase post-jeu sème les états en
  deux passes : d'abord ceux dont la banque de capture détient encore du
  résidu inconnu (vues statiques de la carte, priorité 1 — des états de jeu
  réels **locaux à la zone** que la fermeture n'a jamais résolue), puis le
  reste (priorité 0). Compteur `tas_bank_hits`, ligne stderr
  `TAS shoots: N snapshots seeded (M from residual banks: backsearch
  first)`. Les répertoires d'état écrits avant 0.251.4 (pool v3) ne
  reprennent plus : la reprise repart proprement de zéro.
- **Attribution par `first_seen`, arrêt du worker attract, seuil de
  rendement** (0.251.5) : `methods_pct` n'est plus le prorata de `credit`
  sur la hausse d'une époque (le crédit d'un worker qui tourne en continu
  sans rien trouver gonflait sa part) — chaque octet est crédité à la
  source qui l'a **premièrement** prouvé (journal `first_seen`, par octet) ;
  les lignes session portent la méthode dans l'acteur (tas / rng / attract ;
  acteur 0 = chemins historiques, case statique comme avant), le débordement
  du journal reste compté (`first_dropped` dans le JSON). Le worker attract
  ne tourne plus à rendement nul toute la durée du run : après
  `attract_stall` époques vides (3 par défaut), il est retiré au jeu
  aléatoire depuis le pool (le moins choisi), compté sur stderr. Le seuil de
  rendement par méthode est opt-in : `--yield-window N --yield-min B` somme
  le crédit de chaque méthode sur les N dernières époques ; une méthode sous
  le minimum se réaffecte (attract → rng, rng stagnant → meilleur
  checkpoint), et quand **toutes** y sont le run s'arrête proprement
  (`stop_reason: "yield"`). `tools/romset_batch.py` forward
  `--yield-window/--yield-min`. Mesure sur l'état gelé Zelda : l'ancienne
  attribution créditait « attract s0 » de 315 378 octets connus cumulés ;
  l'attribution first_seen rend la part réelle de l'attract ≈ 0 % —
  l'artefact est confirmé et corrigé.
- **Graines explicites au-delà du dedup saturé** (0.251.6) : la campagne
  Zelda (2 h 15, 99,68 % connu, résidu 1678 o) a exposé une perte —
  l'ensemble de déduplication saturé (16,4 M refus) faisait mourir chaque
  dépôt priority : les 937 instantanés TAS de la phase post-jeu et les
  cibles résiduelles tombaient à « 0 seeded » (la branche de report au
  frontier n'est pas câblée pour le pool partagé). Un dépôt priority est
  une graine explicite (entrée de fermeture, cible résiduelle,
  instantané TAS) : l'ensemble saturé ne peut pas prouver qu'il est déjà
  exploré — il est déposé quand même, compté (`seeds_dedup_bypass`,
  texte et JSON) ; une graine dupliquée coûte une re-exécution, une
  graine perdue coûte la plage. L'inbox priority (plafond 512 par défaut)
  croît maintenant par doublement borné (64 K, repliage de l'anneau
  compté dans `queue_growths`) au lieu de refuser un dépôt massif.
  Tableau octets/heure-CPU Zelda (attribution first_seen, 12,77 CPU-h) :
  statique 16716, tas 12835, fork 7120, random 2306, attract 427 —
  la réaffectation du cœur attract (0.251.5) est justifiée par les
  chiffres.
- **Logo Nintendo prouvé donnée** (0.251.7) : quand la cartouche porte le
  logo canonique à $0104 (les 16 premiers octets vérifiés), la plage
  $0104-$0133 est prouvée donnée au scan statique — le boot ROM la lit
  intégralement à chaque mise sous tension sur tout matériel réel, c'est
  une donnée par construction matérielle, pas une inférence. Un blob
  différent à $0104 (ROM non démarrable) reste intact : la règle prouve
  la position, jamais le contenu. Compteur `logo_data`. Mesure : la ROM
  blargg `09-op r,r` (verrou historique de la campagne 0.250.1 : la
  distribution indirecte du harnais empêchait les fourches d'atteindre
  les cibles) passe à **100,0 % connu** — son résidu de 19 octets était
  la fin du logo que seul le boot lisait.
- **Registres natifs SMS/GG/SG + MSX** (0.251.8) : les tables de ports
  `DpSegaPort` deviennent des entrées `DpIoReg` natives (le modèle
  GB/NES/PCE/MD, `dp_platform_sega` / `dp_platform_msx`) : catégories
  vidéo/son/entrée/série/système décidées par nom de registre, les
  registres événementiels (VDP_STATUS, V/H_COUNTER, GG_START) portent
  `DP_IMPL_EVENT` — la surface des sondes §3.7. Les tables de métadonnées
  restent l'unique source de vérité (adresses, masques de décodage,
  direction) ; la conversion ne perd aucun port (épinglé par le test
  `registry` : compte exact, catégories valides, drapeaux cohérents,
  registre jamais inventé).
- **Liveness registre -> éviction C2 sur PCE** (0.251.9) :
  `deepeel pce explore ... --ctx-cap N --ctx-live` projette la clé de
  contexte sur la section cible : le PC se replie dans la page de 8 KiB
  qui le porte, et la clé porte les blocs matériels que le code de la
  page lit (C1 : VDC/VCE/PSG/timer/manette/IRQ, `live_io` par cellule) —
  même sémantique que `--ctx-live` NES (projection sur ce que la fenêtre
  lit) et MD (mesuré sur Sonic : divise le travail mais aussi la
  couverture, la clé grossière reste le défaut). La ligne de rapport
  nomme la clé utilisée (`section-live pc/regs/MPR`).
- **Correction campagne B-F** : le message du commit 1cb3944 annonce SML2
  « match en 3,8x moins de mur » — erreur, le vrai ratio est **1,9x** : la
  référence SML2 a tourné 15 301 s (4 h 15), pas 8 h 30 (le 3,8x est correct
  pour Zelda seule : 30 606 s -> 8 107 s). Chiffres vérifiés à la source :
  référence Zelda 99,743 % / 1 347 o / 89 plages, finition Zelda 99,68 % /
  1 678 o / 117 (légère régression — les 8 h 30 de fourches de la référence
  ont creusé plus) ; référence SML2 99,431 % / 2 982 o / 263, finition SML2
  99,435 % / 2 961 o / 302 (légère amélioration).
- **Sweep des ROMs de test matériel — mooneye acceptance** (étape C) : 75
  ROMs, 30 s de jeu chacune, critère `residual_bytes == 0` : **72/75 à
  résidu nul**. Les 3 restantes sont des ROMs de timing pur, à 99,98 %
  chacune : `boot_hwio-dmg0` (7 o), `call_cc_timing` (6 o), `call_timing`
  (6 o) — les boucles de mesure de timing elles-mêmes, jamais atteintes en
  30 s de jeu. blargg `cpu_instrs` : 11/11 à 100,0 % connu, résidu 0 ;
  ZEXALL SMS : 100,0 %, résidu 0.
- **Sondes de lecture d'événement §3.7 côté sega** (0.251.11) : un `in`
  sur un port événementiel du registre natif (VDP_STATUS, V/H_COUNTER —
  les entrées `DP_IMPL_EVENT`, GG_START reste aux sondes d'entrée) fourche
  par valeur plausible (bits de statut, phases de compteur de ligne/trame) ;
  la valeur substituée est portée par le chemin en file et lue une fois
  (`in_bus`), la machine parente n'est jamais touchée. Garde de principe :
  jamais de sonde quand une IRQ/NMI est en attente ou sur un chemin de
  fourche IRQ (`skip_irq`) — une substitution ne doit pas masquer une ligne
  d'interruption (c'est la régression qu'a attrapée `sega_hardware`).
  Opt-out `--no-event-probes` ; fourches/coupures comptées (texte, JSON,
  fusion `--jobs`, journal 64 entrées). Mesure A/B Aleste (SMS, 70 M pas) :
  couverture identique (69,897 %, résidu 4309 o), 14 fourches d'événement
  tirées — neutre sur ce jeu, la garde IRQ limite le tir ; aucun faux
  positif observé. cgb_sound/dmg_sound : les singles blargg 12/12 à
  99,98 % (6 o résiduels chacun), les suites complètes restent à 87-88 %
  (harnais audio, CGB listé non émulé) ; `oam_bug` 99,76 %.
- `--tas-dir D` (répétable) : découvre tous les films du répertoire (triés
  par ressemblance de titre ; `.vmv`, `.vbm`, `.bk2`,
  `.gbm`, `.fm2`, `.log`), les films retenus sont loggés sur stderr.
- `--summary f` : profil JSON compact d'une passe — identité ROM, écho de la
  config, résumé de la carte (toutes classes), liste **complète** des plages
  résiduelles, tous les compteurs (y compris ceux que le texte taisait :
  `forks_capped`, `halt_cuts`, `exec_outside`, toute la famille closure),
  arbre (choix, ouverts, issues) et faits de jeu (frames, TAS, raison
  d'arrêt). `--json` gagne les mêmes compteurs et une section `map`.
- `tools/scan_all.py` : campagne multi-ROMs — `scan` applique la recette
  générique à chaque ROM d'un répertoire (30 min de jeu par défaut, films TAS
  minés localement avec assignation exclusive par ressemblance — «
  supermarioland2 » ne pollue pas « supermarioland »), `--full --only <slug>`
  enchaîne une passe à fond avec `--resume`, `digest` agrège les profils en
  `REPORT.md` (couverture, anatomie du résidu, murs et saturations).

### TAS sans limite de temps ni de budget (0.5.0)

Un film TAS est rejoué en entier : `--frames`, `--stagnation` et `--until-static`
attendent la fin de tous les films (seul un SIGINT ou un argument explicite
borne un film). Une coupure du fork explorer pendant le film (halt mort,
glissade dans le padding) n'abandonne plus le film : il reprend à la frame
suivante. Garde-fou : plus de 1000 coupures consécutives sans avancer d'une
frame = machine réellement bloquée, repli en jeu aléatoire. Les deux compteurs
(« TAS cuts absorbed », « wedged-machine fallbacks ») sont rapportés sur
stderr ; une saturation n'est jamais silencieuse.

Dans le PNG, les pixels situés après la fin du fichier (dernière tuile
incomplète) sont noirs : ils ne sont pas « inconnus » et ne comptent pas dans
les pourcentages (0.446.0).

## Fenêtre de surveillance `--watch` (0.5.1)

`deepeel explore ROM --play --tas film.vbm --watch [FPS]` ouvre une petite
fenêtre SDL2 (sans carte ni stats) qui montre l'écran du jeu rejoué par le
TAS, échantillonné à 1..30 images/s en temps humain (défaut 30). Une image
sur 1/FPS s est rendue par la machine du film, les autres ne le sont pas :
le TAS n'est pas ralenti. Depuis 0.249.74 la fenêtre est une **mosaïque** :
une vignette par worker qui rejoue un film (grille choisie pour la plus grande
image, fenêtre redimensionnable), avec le numéro du film, son nom, la frame
courante et la vitesse réelle du rejeu en frames/s (observation de l'outil) ;
un film terminé garde sa dernière image marquée « done ». `Échap` ferme la
fenêtre seule, le run continue. Sans SDL2, l'option affiche un message et est ignorée.

Sur Game Boy, `--watch 60` échantillonne chaque trame émulée. Avec
`DP_WATCH_FPS=0`, la fenêtre SDL2 tourne sans limite de débit.
Une compilation avec `DP_GBL_CGB=ON` affiche les couleurs des cartouches CGB
dans cette fenêtre. Le watch GB utilise l'APU de m0boy pour le son, envoyé
à SDL à 44,1 kHz sur les deux canaux. Pour écouter à vitesse normale,
utiliser `--watch 60` et `DP_WATCH_FPS=60`.

Un BK2 CGB Gambatte qui démarre à l’allumage et cadence ses trames sur le
VBlank peut être rejoué avec son BIOS de 2 304 octets. Deepeel vérifie son
SHA-1 par rapport à `GBC_Firmware_World` et exécute les instructions du
BIOS avant celles de la cartouche.

```sh
DEEPEEL_TAS_CGB_BIOS=/chemin/vers/cgb.bin DP_WATCH_FPS=0 DP_WATCH_SMOOTH=0 \
  deepeel explore jeu.gbc --tas film.bk2 --replay-only --jobs 1 \
  --no-event-probes --no-pointer-scan --no-closure --max-total 0 --watch 60
```

## Copies des longues sessions, provenance, sources sœurs, identité des films (0.22.0)

Quatre corrections génériques du moteur et de la carte, mesurées sur toute la
campagne (observations de l'outil, pas des mesures de matériel).

- **Copies des sessions** : le traceur de boucles de copie n'émettait un
  enregistrement qu'en fin de chemin ; une lecture ROM ou une écriture VRAM
  hors fenêtre (IRQ, routine suivante) **réinitialisait** la fenêtre accumulée
  sans l'émettre. Une session jouée (un TAS entier) perdait ainsi presque
  toutes ses copies réelles. La fenêtre est désormais émise avant d'être
  réinitialisée (même règle des ≥ 2 itérations). Ligne de rapport
  `copies: N records, M emitted at window breaks, K dropped by the cap` ; le
  plafond `max_copies` est compté (`copies_dropped`), plus jamais silencieux.
- **Provenance réellement exécutée** : `closure_rounds` quittait la fonction
  (`return`) au premier tour sans graine — la passe de provenance et la
  closure finale ne tournaient jamais (« 0 data bytes static » partout).
- **Closure par flot garanti** : un successeur d'instruction exécutée (ou
  d'une ligne droite déjà garantie) traverse une marque heuristique `table`
  du scan de pointeurs — le flot de contrôle prouve une instruction. La
  garantie tombe après un `CALL`/`RST` (données en ligne après un appel) ;
  padding, data verbatim et opcodes illégaux arrêtent toujours. Chaque état
  est visité au plus deux fois (garanti / non garanti) : borné.
- **Sources sœurs d'une copie** (`DP_DF_SIBLING`, classe `inferred-data`) :
  une copie ROM→VRAM *verbatim* (≥ 16 octets) dont l'adresse source est un
  mot d'une table ROM lue (mots contigus, non exécutés, lus ou pointeurs,
  même fenêtre, ≤ 64 entrées) rend les autres entrées de la table sources de
  même longueur — les tuiles d'un niveau jamais joué, chargées par le même
  chargeur. Refus comptés (une plage sœur sur du code naturel), plafonds
  comptés ; ligne stderr `copy siblings: tables, ranges, bytes (refused,
  caps)` ; compteurs `sib_*`. Une inférence ne masque jamais une observation.

Campagne `scan_all` bornée (300 s de jeu par ROM, `--jobs 7`, deux passes
parallèles ; le moteur est déterministe : deux passes de référence
identiques à l'octet) :

| ROM | 0.13 (référence) | 0.22 | résidu |
|---|---|---|---|
| Super Mario Land | 99,826 % | 99,991 % | 114 → 6 o |
| Zelda LA | 91,70 % | 91,88 % | 43 513 → 42 590 o |
| Mystic Quest | 90,27 % | 90,81 % | 25 516 → 24 105 o |
| SML2 | 85,20 % | 86,85 % | 77 606 → 68 925 o |
| Pokémon Jaune | 77,55 % | 80,30 % | 235 455 → 206 592 o |

La part déduite **baisse** sur SML2 et Pokémon : les copies des sessions sont
de l'observation nouvelle. Aucun octet de code n'est étiqueté data par la
règle des sœurs (contrôle : décodage des plages nouvellement déduites).

Règles essayées puis **écartées** (elles étiquetaient du code en data) :

- *bords mixtes code|data* (trou après un terminateur `RET`/`JP`, ou avant du
  code atteint par saut) : sur Zelda, ~43 % des octets ainsi déduits se
  décodent en vraies routines jamais exécutées (`call $3B8D … ret`) ;
- *segments entre cibles d'une table de pointeurs copiée* : une table de
  routines non exécutées (Zelda 1:$6027) passe pour des segments de données ;
  exiger une lecture observée du segment la rend inopérante là où il n'y a
  pas de jeu.

Limite connue de la règle préexistante `data|data` (≤ 1024 octets) : une
marque `table` (heuristique) compte comme bord de data ; des routines non
explorées encadrées de faux pointeurs deviennent ainsi `inferred-data`
(vu sur Zelda 6:$53B8, Pokémon 15:$6870). L'exclure entièrement fait
s'effondrer la carte (Mystic 90 % → 53 %) : dans les banques de tuiles la
règle est juste ; elle reste donc, documentée.

Super Mario Land : les 6 octets restants (1:$58D1, $5915, $592D–$592F, $5953)
sont dans le flux de niveau du monde 4, comme les tuiles de 1:$47F2–$4FB1
(désormais `inferred-data` par la règle des sœurs). Le monde 4 n'est jamais
joué : les films TAS désynchronisent au jeu bonus de 1-3 — lot tiré de
`DIV & 3` en $3E7D ; un décalage de phase de DIV donne le bon lot, puis
l'aléa des poissons de 2-1 (DIV encore) diverge : la phase de DIV n'est pas
reproduite au cycle près par rapport à VBA/Gambatte.

**Identité des films TAS** : l'attribution des films par `scan_all.py` se
fait au nom de fichier ; deepeel vérifie maintenant l'identité de la ROM
enregistrée dans le film — SHA-1 du `Header.txt` BizHawk, checksums d'en-tête
et global de l'en-tête VBM ($31-$33). Un film d'une autre révision est
**refusé** et journalisé (`TAS … refused: recorded on another ROM`),
`--tas-any-rom` le force. Sur Super Mario Land World, quatre des sept films
visaient la Rev A et désynchronisaient par construction (Gambatte lui-même
décroche en 2-1 en rejouant le BK2 Rev A sur la ROM World).

**Fidélité de la machine** : les écarts entre m0boy et deux références
indépendantes (SameBoy et Gambatte, identiques entre elles instruction par
instruction et cycle par cycle sur la zone étudiée) sont corrigés dans le
runtime m0boy ; deepeel compile ce runtime avec `GBL_ACCESS_BLOCK=1`
(blocage VRAM/OAM par mode). Rapport : `docs/m0boy-fidelite.fr.md` (rétroporté dans m0boy, commit `645df84`).

## Rejeu TAS : trame 0 à la mise sous tension, profil de synchronisation VBA (0.24.0)

Diagnostic fait contre une référence : le cœur GB de VBA-rr v24 (« V8 »,
`/home/m/dev/vba-rerecording`) compilé sans affichage rejoue le film
`muggv3` jusqu'en 4-3 sur la ROM World (le cœur « V7 » de v23 désynchronise
lui-même). Comparaison trame par trame des hachages de WRAM (hors pile $CFxx
et pilote sonore $DFxx), puis des traces d'instructions à la première trame
divergente. Trois causes :

- **Trame 0 = trame de mise sous tension** (bogue générique de deepeel, tous
  formats) : l'entrée de la trame 0 d'un film est tenue dès la première
  instruction (VBA comme BizHawk), chaque vblank fournit ensuite la trame
  suivante. deepeel fournissait la trame 0 à la première vblank : tout film
  était rejoué **une trame en retard** (symptômes : compteur de trames du jeu
  $FFAC à +1, DIV à +18 aux tirages aléatoires). Corrigé dans `sessions.c`.
- **Lecture de DIV en fin d'instruction** (particularité de VBA) : le cœur V8
  décompte les cycles d'une instruction *avant* de l'exécuter ; ses lectures
  de registres voient la fin de l'instruction, 4 cycles après l'accès matériel
  (dernier cycle machine). Sur SML cela décide la lecture de DIV en $5A76
  (fin du jeu bonus de 1-3).
- **Horloge de trame LCD éteint** (convention de VBA) : LCD éteint, l'horloge
  de lignes de VBA garde sa phase ; une trame se termine à chaque passage
  LY 144→145 une fois l'écran blanc affiché ((150 − LY) lignes + 49 cycles
  machine après l'extinction). m0boy redémarrait une trame virtuelle de
  70 224 cycles à l'extinction. Le matériel n'a pas de vblank LCD éteint :
  ce sont deux conventions de trame, celle du film fait foi.

Les deux particularités sont des **réglages de synchronisation de film** du
runtime m0boy (`gbl_sync_div_skew`, `gbl_sync_vba_off_clock`, défaut 0 =
comportement matériel, chemin C seulement), exposés dans `DpGblApi`. deepeel
les arme sur la machine d'un worker **seulement pendant qu'il rejoue un VBM
binaire** (ligne stderr `VBA sync profile`) et les remet à 0 quand le film se
termine ou que la machine est déclarée bloquée : le jeu aléatoire, le
fork-explorer et les autres films tournent avec la temporisation matérielle.
m0boy reste fidèle (SameBoy et Gambatte concordent avec lui) ; seul le rejeu
reproduit l'émulateur d'enregistrement, comme les « sync settings » de
BizHawk. Le format du film est consigné dans `DpTas.recorder`.

Résultat (observation de l'outil) : Super Mario Land World, films seuls
(`--tas-solo`) — `muggv3` atteint le monde 4 ; **100,0 % connus, 0,0 %
déduits, résidu nul** (0.22 : 99,991 %, 6 octets du flux du monde 4).

Deux corrections de campagne vont avec :

- **`--tas-solo` sans film jouable** : si tous les films sont illisibles ou
  enregistrés sur une autre révision (refusés par l'identité), le mode solo
  s'arrêtait à la trame 0 — aucune session jouée, en silence (Zelda France :
  ses trois films visent d'autres versions). deepeel le signale
  (`TAS solo: no movie loaded (N refused), random play until the time limit`)
  et garde la foule normale jusqu'à `--time-limit`.
- **`scan_all.py`** : deux révisions au même titre d'en-tête (`SUPER
  MARIOLAND` World et Rev A) partageaient le même répertoire de sortie ; le
  nom de fichier départage désormais (`unique_slugs`). Un film à égalité de
  score va à chacune ; l'identité de deepeel refuse la mauvaise révision.

Campagne `scan_all` bornée (300 s, `--jobs 7`), observations de l'outil :

| ROM | 0.22 | 0.24 | résidu |
|---|---|---|---|
| Super Mario Land (World) | 99,991 % | **100,0 %** | 6 → 0 o (0,0 % déduit) |
| Super Mario Land (Rev A) | — | 99,7 % | 170 o (films Rev A encore désynchronisés) |
| Zelda LA (France) | 91,88 % | 92,5 % | 42 590 → 39 579 o |
| Mystic Quest | 90,81 % | 90,8 % | 24 105 → 24 105 o |
| SML2 | 86,85 % | 89,3 % | 68 925 → 56 041 o |
| Pokémon Jaune | 80,30 % | 80,8 % | 206 592 → 201 161 o |

## Compatibilité TAS hors de m0boy, profil VBA 1.7.2, diagnostic Rev A (0.25.0)

**Séparation** : m0boy ne garde que les corrections matérielles (fidélité
DMG vérifiée contre SameBoy et Gambatte). Les réglages de synchronisation de
film (`gbl_sync_div_skew`, `gbl_sync_vba_off_clock`) ne sont pas du
matériel : ils vivent dans deepeel, `cmake/m0boy-tas-compat.patch`, appliqué
à une **copie** du runtime dans l'arbre de build (`m0boy/cmake/gb_variants.cmake`,
`DP_GBL_PATCH`). Si m0boy évolue au point que le patch ne s'applique plus, la
construction s'arrête en le disant.

**Profil VBA 1.7.2** (VBM de version mineure 0 : VBA 1.7.2 rerecording
jusqu'à VBA-rr v23.0, cœur « V7 ») :

- l'entrée de la trame k est lue à la k-ième vblank (pas à la mise sous
  tension, contrairement à v23.1+/v24 et BizHawk) ;
- aucune trame tant que le LCD est éteint (une toutes les 600 longueurs de
  trame au plus, pour que le crochet de trame de l'hôte tourne encore) ;
- au rallumage, la ligne 0 dure dix lignes en mode 0 (VBA charge la durée du
  mode 1), sans le front STAT LYC=0 immédiat.

Profil **partiel**, assumé : ces cœurs ont aussi des défauts CPU que deepeel
ne reproduit pas (`RES b,(HL)` en 12 cycles au lieu de 16, réveil de HALT sur
STAT/timer décalé, DIV à 0 au démarrage). Ils s'accumulent dans la phase de
DIV, et le jeu bonus de 1-3 tire `DIV & 3` : sur Super Mario Land Rev A,
TheAxeMan (rr 9), xenos (rr v19.2) et mugg-hard (v21) suivent désormais le
cœur V7 trame pour trame jusqu'au jeu bonus (puis 2-1) au lieu de mourir en
1-2, mais le prix tiré diffère (V7 lit $D2, m0boy $D3) et le film décroche.
Le cœur V7 lui-même ne synchronise pas xenos (enregistré sur une version
antérieure, introuvable à l'identique). Le film BizHawk « Small Only 100% »
est enregistré en mode GBC (matériel CGB non émulé).

Couverture Rev A inchangée (observation de l'outil) : 99,7 %, 170 octets du
contenu des mondes 3 et 4, que seul un film synchronisé jouerait.
Super Mario Land World : toujours 100,0 % (0,0 % déduit) avec le patch.

## Carte PNG compressée, 1 pixel par octet, chaleur d'usage pour m0boy (0.26.0)

- **PNG par défaut et compressé** : `--map P` écrit le PNG sauf si P finit
  par `.map` ou `.txt` (texte) ; sans extension, `.png` est ajouté. L'image
  passe par zlib (niveau 9, `compress2`) au lieu de blocs DEFLATE « stored »,
  et toutes les charges utiles vont dans des chunks **zTXt** (zlib), snapshots
  compris (`deepeel_snapshot`). Les anciens fichiers (stored, tEXt) restent
  lisibles. zlib devient une dépendance (`find_package(ZLIB)`).
- **1 pixel = 1 octet** : chaque banque est une tuile de 128×128 pixels (une
  ligne par 128 octets), colorée par la classe exacte de chaque octet — les
  vraies zones, plus de cellule de 64 octets à la classe dominante. À droite
  de chaque banque, un **panneau de chaleur** de même géométrie : usage joué,
  échelle log2, du violet sombre au jaune pâle (légende en bas).
- **Usage réel seulement** : `play_exec_hits` / `play_data_hits` comptent les
  instructions exécutées (octet d'opcode) et les octets ROM lus par les
  sessions jouées (TAS, aléatoire, attract, humain), jamais les chemins forcés
  du fork-explorer. Tous les compteurs par octet saturent à 2³²−1 au lieu de
  reboucler ; les plafonnements sont comptés (`hits_saturated`, rapport texte
  et JSON).
- **Statistiques par zone** (`src/report/heat.c`) : une zone = une ligne du
  `.map` ; octets, exécutions et lectures jouées, rang par usage, et
  **ensemble chaud** (les zones qui portent 90 % de l'usage). Sorties :
  top 20 dans le rapport texte, bloc `heat` du JSON et de `deepeel_meta`,
  chunks du PNG :
  - `deepeel_heat` : `bank start end class bytes exec reads rank hot`, toutes
    les zones ;
  - `deepeel_cov` : le `.cov` joué (hits 32 bits des sessions), débuts
    d'instruction seulement, plages de données prouvées en une ligne avec une
    5ᵉ colonne de longueur ;
  - `deepeel_rom` : lectures jouées par page de 256 octets (format
    `--rom-profile` de m0boy).
- `--cov` garde son format (hits désormais 32 bits, plus plafonnés à 0xFFFF).
- **m0boy** lit ce PNG : `gbrecomp --coverage x.map.png` prend `deepeel_cov`
  (classement du budget de flash par les comptes joués) et, sans
  `--rom-profile`, `deepeel_rom` pour choisir les blocs ROM résidents.
- **m0boy lit aussi le `.cov` directement** (interface de consommation, axe 9
  du plan) : `--coverage campagne.cov` — le format « gbl coverage v1 » de
  deepeel est le format natif du recompilateur (`bank addr flags(1=exec,
  2=entry,4=speculative,8=data) hits`, plages de données prouvées avec une
  5ᵉ colonne de longueur). Une campagne deepeel complète pilote donc la
  recompilation sans découverte propre côté m0boy. Mesure bout-en-bout
  (Super Mario Land World, `.cov` de la campagne TAS deepeel, 42 706
  enregistrements) : 6 963 instructions compilées en 74 régions,
  **interpreter-only 0**, 21 125 enregistrements de données prouvées laissés
  en données — la recompilation sans interpréteur tient déjà sur une
  couverture partielle ; ce qui reste à 100 % est la couverture elle-même
  (axe 10), pas le repli.

Super Mario Land World (TAS muggv3) : PNG de 146 Ko contre 155 Ko pour
l'ancien format, qui ne portait qu'une image par cellules de 64 octets et le
`.map` (image + carte : 26 Ko au lieu de 155 Ko) ; l'ensemble chaud tient en
23 zones, 7 241 octets (moteur en banque 0, banque 3). Observations de
l'outil, pas des mesures de matériel.


## Journal des versions

Les notes de version (0.29.0 et suivantes) et les comptes rendus de campagne sont dans `docs/GB-HISTORIQUE.fr.md`.
