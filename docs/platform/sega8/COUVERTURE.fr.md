# Master System, Game Gear et SG-1000 : exploration et couverture

Le moteur Sega historique est retiré depuis la version 0.371.0 : `deepeel z80 explore` utilise le noyau commun. Le CPU
et les machines viennent de m0boy (`targets/sg1000/runtime`, `targets/gamegear/runtime`). Le
[MSX1](../msx/COUVERTURE.fr.md) partage le CPU Z80.

## Utilisation

    deepeel regs sg|sms|gg
    deepeel z80 dis jeu.sms 0100 24                  # offset physique hexadécimal
    deepeel z80 explore sg|sms|gg jeu [options du noyau] [--entry banque:adresse]
        [--mapper auto|sega|codemasters|korean150] [--seed-banks] [--music-index [FICHIER]]

L'en-tête copieur de 512 octets est retiré. Limites de chargement : 48 Kio en SG-1000 sans mapper, 4 Mio en SMS/GG.

`--mapper` (SMS/GG) : `auto` suit l'heuristique de m0boy ; le choix est inscrit au rapport et reste une hypothèse de
carte. Un checksum peut ressembler à la signature Codemasters. `korean150` est le seul profil du Super Game 150
(fenêtres de 8 Kio, images de 2 Mio au plus).

`--music-index` sème les points `init`/`play` des rips dont le CRC32 du fichier brut ou le jeu correspond ; une graine
que le dump ne peut pas montrer est refusée et comptée.

## CPU

- AF/BC/DE/HL, registres alternatifs, IX/IY, SP/PC, I/R, IM, IFF1/IFF2,
  HALT et délai d'EI sont ceux du moteur m0boy.
- Les familles de décodage sont base, CB, ED, DD, FD, DDCB et FDCB. Les
  préfixes d'index successifs choisissent le dernier index ; ED ignore cet
  index. Les formes non documentées (IXH/IXL, IYH/IYL, SLL, destinations
  registre des CB indexés, alias ED et NOP ED) sont conservées.
- Toutes les conditions NZ/Z/NC/C/PO/PE/P/M sont classifiées ; une fourche
  retourne uniquement le drapeau testé. Pour DJNZ, B est choisi pour
  obtenir l'autre issue après décrément. Les répétitions ED sont reconnues
  séparément : elles sont réellement exécutées, pas assimilées à un JR.
  Leurs deux issues sont aussi sondées : BC pour LDIR/LDDR, BC et la
  comparaison A/(HL) pour CPIR/CPDR, B pour INIR/INDR/OTIR/OTDR. Les
  registres d'entrée de la copie sont ajustés avant l'exécution, afin que
  le CPU calcule lui-même les effets et drapeaux de chaque variante.
- Le décodeur statique refuse toute instruction tronquée et toute chaîne de
  préfixes occupant l'espace d'adressage entier. Il ne lit pas le bus IO.
- INT respecte IM0/IM1/IM2 et EI ; NMI est prioritaire et conserve IFF2.
  **Limite du moteur importé : IM0 exécute les vecteurs RST, pas un opcode
  arbitraire fourni par un périphérique.** Ne pas généraliser ce support à
  toute machine Z80 sans adapter ce cas.

Référence CPU : [manuel constructeur Zilog UM0080](https://www.zilog.com/docs/z80/um0080.pdf).
Les tests exécutent les conditions et les modes d'interruption ; parcourir
les sept familles de 256 opcodes vérifie décodage/formatage, et ne constitue
pas une validation exhaustive de chaque effet ou timing du CPU.

## Bus et matériel

Les ports Z80 constituent un espace **distinct de la mémoire**. Le registre
les décrit par masque/valeur et sens d'accès : par exemple `$BE` et ses
miroirs sont les données VDP, `$BF` est lu comme statut et écrit comme
commande. Le haut du port 16 bits est ignoré par les décodeurs de ces
consoles. Le registre liste aussi les registres indirects du VDP ; ils ne
sont pas de fausses adresses de mémoire CPU.

| Système | Mémoire | Interruptions et particularités |
|---|---|---|
| SG-1000 | Cartouche `$0000-$BFFF`, RAM 1 Kio répétée dans `$C000-$FFFF`, VRAM 16 Kio par ports | TMS9918A, huit registres ; VBlank INT, activation R1.5 et acquittement par statut ; Pause NMI `$66` ; SN76489 ; pas de CRAM |
| SMS | Trois fenêtres ROM de 16 Kio, RAM 8 Kio `$C000-$DFFF` répétée à `$E000` | VDP mode 4 et modes hérités, onze registres, CRAM 32 octets ; IRQ ligne R0.4/R10 et frame R1.5 partagent INT ; Pause NMI ; contrôle TR/TH |
| GG | Fenêtres ROM/RAM comme SMS ; fenêtre LCD 160×144 du raster | CRAM 64 octets, couleurs sur deux octets ; Start lu au port 0, pas une Pause NMI ; ports EXT parallèle/série et stéréo 1..6 |

Le mapper Sega conserve les premiers `$400` octets en banque 0, sélectionne
les trois fenêtres avec `$FFFD-$FFFF`, et expose la RAM cartouche via
`$FFFC`. Une écriture mapper touche aussi le miroir de RAM sous-jacent.
Le moteur SMS/GG générique de m0boy détecte les profils Codemasters et
Korean150 ; `--mapper sega|codemasters|korean150` peut remplacer cette
autodétection. Les autres mappers nécessitent encore un profil. Les index des
cartes sont toujours des offsets physiques compacts :
`bank * 0x4000 + (addr & 0x3FFF)` pour une vue en banques de 16 Kio. Les
fenêtres de 8 Kio du Korean150 se convertissent dans ce même espace physique.

**La frontière ROM dépend du système** : en Sega `$8000-$BFFF` peut être de
la ROM. Les règles GB qui excluent ces adresses ne sont donc pas réutilisées.
L'exécution en RAM ou hors image compte dans `exec_outside`, sans écrire à
une adresse CPU équivalente dans la carte ROM.

Le registre est une description du matériel, pas une affirmation que chaque
périphérique est simulé. En particulier, le moteur importé ne fournit pas
une simulation complète du lien GG, du FM japonais, du BIOS et des bus flottants,
des périphériques TH ou de chaque révision/région. Les ports série GG sont
partiels ; la stéréo n'est pas une preuve de rendu audio. SG-1000 utilise
ici une carte de base **sans RAM cartouche**, sans SC-3000/PPI ni extensions.
Le calendrier importé est NTSC ; il ne faut pas en déduire un timing PAL.

Le pont complète les entrées numériques du profil **SMS export avec Reset
présent** : deux pads, bits Up/Down du pad 2 dans `$DC`, autres directions
et boutons dans `$DD`, Reset actif bas en bit 4 de `$DD`. Reset est lu par
le logiciel : le pont ne remet ni CPU ni RAM à zéro en le pressant.
Les directions/niveaux TR et TH du port `$3F` sont pris en compte pour les
lectures ; les niveaux de sortie TR remplacent les boutons 2 tant que ces
broches sont configurées en sortie. Les entrées supplémentaires du pont
sont incluses dans les snapshots et dans le bus CPU, pas seulement dans
le dump de registres. Le câblage est décrit dans le
[manuel logiciel Sega](https://www.shadow-eclipse.net/tipus_manuals/consoles/sega/Sega%20Master%20System%203%20Manual.pdf).
Les particularités japonaises, le Reset absent de certaines révisions,
le latch horizontal et les périphériques de tir/pointage restent à profiler.
Le profil GG natif n'accepte ni second pad, ni Pause console, ni Reset SMS.

Références et points d'audit : les sources `targets/sg1000/runtime/` et
`targets/gamegear/runtime/` de m0boy, `cores/sg1000/` de gm0 ;
[manuel matériel Sega Game Gear](https://segaretro.org/images/1/16/Sega_Game_Gear_Hardware_Reference_Manual.pdf).
Le fait qu'une information figure dans un manuel ne valide pas son
implémentation : chaque surface ajoutée au moteur demande un test observable.

Contrôle mémoire `$3E` (SMS : `(port & $C1) == 0` ; GG : octet bas) : les bits actifs bas 6, 4 et 2 activent
cartouche, WRAM et entrées sur SMS ; sur GG seul le bit 4 agit dans ce profil sans BIOS. Désactiver la cartouche SMS
retire aussi le premier Kio fixe et bloque les écritures de mapper et de SRAM. Le BIOS, le déplacement de SRAM par
`$FFFC.4` et les conflits de bus ne sont pas modélisés.

Synchronisation des films : [SYNC.fr.md](SYNC.fr.md). Recompilation : [RECOMPILATION.fr.md](RECOMPILATION.fr.md).

## Surfaces matérielles (norme §3)

| Surface | État | Exigé |
|---|---|---|
| Z80, VDP (TMS9918 / mode 4), PSG SN76489 | ✅ | **Type** : port VDP → tiles/tilemap/palette selon l'adresse VRAM/CRAM ; PSG → music |
| `$3E` contrôle mémoire, mappers sega/codemasters/korean150 | ✅ | — |
| Pause NMI | ✅ | — |
| V/H-counter `$7E/$7F`, statut VDP `$BF` | **sondes de valeur** 0.251.11 (§3.9) : fourche par valeur plausible, garde « jamais sur IRQ en attente », `--no-event-probes` | ✅ |
| YM2413 FM (SMS japonaise) | ◐ 0.156 : écritures `$F0/$F1` observées et typées « music » dans le rapport (la puce n'est pas émulée) | Obs. + **Type** music |
| Phaser, paddle, lunettes 3D, port de lien GG | ◐ 0.251.19 : les sondes d'événement couvrent **les lignes que les sondes d'entrée ne modélisent pas** — TH A/B sur `$DD` (les détections phaser/paddle/3D bifurquent) et bits région/écran de `$00` GG (0x00/0x40) ; les touches pad, Pause et Start restent aux sondes d'entrée (pas de double emploi), et `input_masks 0` désactive aussi ces sondes-là. Le protocole réel (position phaser/paddle, obturateur 3D) reste non émulé (TH modélisé côté pont `backend_gg.c`) | **Sonde** ✅ ; émulation : libretro/limite |
| Fidélité TAS vs référence (GPGX) | 0.251.22 : les films BizHawk SMS rejoués en entier sur le banc GG/SMS — **Sonic SMS 5129S/6255S** : RAM de gameplay `$C000-$CFFF` identique sur 99,95 % des trames, le film va jusqu'au bout ; **Alex Kidd (5136S/3154M)** : film complet, divergence de gameplay par plages dès la trame 68 (signature front de bouton ±1 trame, harnais réparé : débordement `dut_row` 192 lignes, écrans 160×192, identité MD5 des en-têtes SMSHawk) — chasse ouverte (détails `docs/platform/sega8/COUVERTURE.fr.md`) | Sonic convergé ; Alex Kidd : à démêler |
