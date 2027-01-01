# Neo Geo — contre-vérification de l'audit

Contre-vérification (27/12/2026) des écarts à impact élevé ou moyen de [neogeo.fr.md](neogeo.fr.md), par lecture du
code et du NeoGeo Development Wiki (`Z80_port_map`, `Palettes`, `Memory_mapped_registers`). Les corrections sont dans
m0boy, épinglées par `tests/test_neogeo_hw.c` (vu en échec avant). Les numéros sont ceux de la section 13.

Effet sur les jeux : Metal Slug et Top Hunter, démarrés par le BIOS HLE et laissés 6000 trames sans entrée, donnent
les mêmes empreintes (WRAM, VRAM, palettes, registres YM, RAM Z80, toutes les 500 trames) avant et après. Aucun film
TAS n'a été rejoué.

| N° | Écart | Verdict | État |
|---|---|---|---|
| 1 | Carte mémoire absente | confirmé par lecture | corrigé le 1er janvier 2027 côté machine : carte 8 bits de 2 Kio en `$800000`, état en `$380000`, deux verrous d'écriture, `neogeo_host --card FICHIER` (test `neogeo_hardware_behaviour`). Carte absente par défaut. Les services `CARD` du BIOS HLE restent absents (`--card` exige le vrai BIOS) : les documents locaux ne donnent ni la somme de contrôle des FAT ni la signature complète |
| 2 | Chiffrements et protections absents (CMC, SMA, PCM2, PVC) | confirmé ; les P chiffrées sont refusées | à faire (chantier par famille) |
| 3 | Banques de la couche fixe absentes | confirmé par lecture | à faire avec le n° 2 (ne concerne que ces cartouches) |
| 4 | Services calendrier, HOW_TO_PLAY, CARD_ERROR muets en HLE | confirmé par lecture | à faire ; la page Calendar des références est vide, le format reste à sourcer |
| 5 | Miroirs des ports Z80 | confirmé (masque `$0C`, `$1C` pour la NMI) | corrigé |
| 6 | Écriture d'un octet en palette | confirmé | corrigé (octet recopié sur les deux moitiés) |
| 7 | SRAM sans persistance | confirmé par lecture | à faire (hôte ; pas un écart du matériel émulé) |
| 8 | Offset du boot HLE différent de la doc | confirmé : 281 / 56 954 900 (Metal Slug), la doc disait 280 / 56 770 562 | doc annotée ; non remesuré contre le vrai BIOS, code non changé |
| 9 | Wait states cartouche et carte absents | non vérifié en détail | non changé : temporisation, à mesurer avant tout changement (films) |
| 10 | Niveaux du YM2610 non comparés | exact : aucune comparaison | à faire (comparateur de flux) |
| 11 | Branches `TRACE_UNPORTED` du BIOS HLE | confirmé par lecture | à porter au fil des jeux qui les atteignent |
| 12–22 | Faibles | non revérifiés | à faire si utile |
