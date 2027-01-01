# Mega Drive — contre-vérification de l'audit

Contre-vérification (27/12/2026) des écarts à impact élevé ou moyen de [megadrive.fr.md](megadrive.fr.md), par
lecture du code et de `genvdp`/`gen-hw`. Les corrections sont épinglées par le test m0boy
`megadrive_full_bus`, vu en échec avant (19 contrôles, plus le silence du PSG). Les numéros sont ceux de la
section 11 de l'audit.

Les films Gens Sonic 1 (2410M) et Streets of Rage (1064M), rejoués en profil Gens avant et après, donnent la
même RAM de travail et la même image aux trames échantillonnées (8 et 6 trames, jusqu'à 50 000 et 20 000).
Les empreintes audio changent (PSG). Aucun autre film n'a été rejoué.

Tableau actualisé le 02/01/2027 : les lignes corrigées par `878505b5` (27/12) étaient restées « à faire » ;
`megadrive_full_bus`, `megadrive_render` et `megadrive_vulkan` passent.


| N° | Écart | Verdict | État |
|---|---|---|---|
| 1 | Shadow/highlight absent | confirmé | corrigé (m0boy `878505b5` : rendu logiciel et shader) |
| 2 | Entrelacement absent | confirmé | corrigé (`878505b5`, mode 2 compris) |
| 3 | PAL non modélisé | confirmé | corrigé (`878505b5` : 313 lignes, V30, bit PAL, compteur V) |
| 4 | DMA fill faux | confirmé (pseudo-code de `genvdp`) | corrigé |
| 5 | Compteur HV incomplet | confirmé (H toujours 0, V sans saut) | corrigé (`878505b5` : H et sauts de V d'après `genvdp`) ; les films n'ont pas été rejoués depuis |
| 6 | Manette 6 boutons | partiellement confirmé : pas de retour à zéro après inactivité, et la phase des zéros est suspecte. La suite d'impulsions de `gen-hw` contredit l'usage connu des émulateurs (non vérifié) | non changé : départager avec un document Sega ou une ROM de test |
| 7 | Écriture data port en mode lecture arrête la machine | confirmé | corrigé (ignorée) |
| 8 | DMA copy ignore le registre 15 | confirmé | corrigé |
| 9 | SSF2 et EEPROM absents | confirmé par lecture | à faire |
| 10 | FIFO et bits de statut absents | confirmé | non changé (temporisation) |
| 11 | DMA 68000 synchrone, débits approchés | confirmé ; débits calés sur Gens et les films | non changé |
| 12 | Registre n'efface pas le code, accès data n'efface pas l'écriture en attente | confirmé | corrigé |
| 13 | H32 sorti sur 320 colonnes | confirmé | à faire : le compositeur GPU n'a qu'une largeur d'image, la présentation commune est à étendre |
| 14 | Banque Z80 limitée à ROM, RAM et PSG ; BUSREQ sans latence | confirmé | non changé |
| 15 | PSG : atténuation 15 audible | confirmé | corrigé |
| 16 | VSRAM au-delà de $4F, adresse VRAM impaire, miroirs VDP | confirmé | corrigé (miroirs `$C00020-$DFFFFF` : `878505b5`) |
| 17 | RAM sans miroirs, zones non décodées en faute | confirmé | corrigé (`878505b5` : miroirs, zones inutilisées lisibles, blocage réel à `$800000` et hors miroirs VDP) |
| 18 | Exceptions 68000 absentes | non revérifié en détail | à faire |
| 19 | E/S incomplètes | confirmé en partie (port 2 trois boutons, pas de port 3) | non changé |
| 20 | Pont deepeel : état et empreinte | `dp_mdmach_load` rétablit les pointeurs utilisés ici ; l'empreinte sans registres Z80/YM/PSG est confirmée (choix de l'exploration) | non changé |
