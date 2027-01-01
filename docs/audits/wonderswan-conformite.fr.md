# WonderSwan — contre-vérification de l'audit

Contre-vérification (27/12/2026) des écarts à impact élevé ou moyen de [wonderswan.fr.md](wonderswan.fr.md), par lecture
du code et du Sacred Tech Scroll (`stsws`). Les corrections sont épinglées par `ws_color_test` (m0boy, et
`wonderswan_vulkan` pour le shader) et `tests/test_ws_bridge.c` (`ws_bridge`), vus en échec avant. Les numéros sont
ceux de la section 13 de l'audit.

Non vérifié sur films ni sur ROM réelle. Le runtime suit volontairement le cœur BizHawk dans le mode qu'utilisent les
hôtes de jeu (`bizhawk_timing`) : les écarts au matériel qui viennent de là ne sont pas changés sans film pour juger.
Passent après correction : `wonderswan_color`, `wonderswan_cpu`, `wonderswan_end_to_end`, `wonderswan_vulkan`
(301 trames identiques au logiciel).

| N° | Écart | Verdict | État |
|---|---|---|---|
| 1 | Barème de cycles V30MZ | non revérifié instruction par instruction ; le code dit suivre des mesures du cœur de référence | non changé : temporisation (films) |
| 2 | DMA général en mode BizHawk : instantané, toujours croissant | confirmé, voulu (commentaire du code ; le chemin matériel existe hors de ce mode) | non changé |
| 3 | Entrée d'interruption, ombre après `RETI`, IRQ clavier | confirmé pour l'IRQ clavier (`stsws`), absente comme dans BizHawk ; le reste est de la temporisation | non changé |
| 4 | Priorité sprites / écran 2 | confirmé (`stsws` : le premier sprite opaque **et** non masqué) | corrigé (logiciel et shader) |
| 5 | Instant de la copie OAM | non revérifié | non changé : temporisation |
| 6 | Bus ouvert `$90` en mono | confirmé (`stsws`) | à faire avec un film |
| 7 | LFSR du bruit canal 4 coupé | voulu (BizHawk, commentaire du code) | non changé |
| 8 | Hyper Voice : port `$68` | incertain (`stsws` cite une source divergente) | non changé |
| 9 | Banque de RAM cartouche au reset | confirmé | corrigé (sans effet jusqu'à 64 Kio ; le démarrage BizHawk réécrit le port) |
| 10-11 | EEPROM, RTC, persistance | confirmés (`stsws`) | corrigés : `Done` remis à zéro (cartouche), EEPROM interne à la taille mono hors mode couleur, `AM/PM` en mode 24 h, valeurs par défaut des dates invalides, registre d'alarme en écriture seule comparé brut, fréquences RTC (une octave de trop bas), `ws_pc` sauvegarde les EEPROM ; restent les ports impairs en bus ouvert sur mono (la largeur de l'accès n'arrive pas au bus) |
| 12 | Manettes des hôtes | confirmé : `ws_pc` met les flèches sur le pavé Y, `player` sur le pavé X ; le clavier de deepeel mélange aussi les pavés | non changé : choix de disposition, et les masques deepeel sont enregistrés dans des sessions. En revanche les films ne lisaient pas les colonnes `X2 X4 Y2 Y4` (non signalé tel quel) : corrigé |
| 13 | Rebouclage des sprites 127 → 0 | confirmé (`stsws`) | corrigé (logiciel et shader) ; `VTOTAL`, veille LCD, latence de ligne à faire |
| 14 | Pont deepeel : `set_pc`, drapeaux tronqués, inversion `LE/G` | confirmé ; `BE` ne s'inversait aussi que dans un sens | corrigé ; les étiquettes des registres non revérifiées |
