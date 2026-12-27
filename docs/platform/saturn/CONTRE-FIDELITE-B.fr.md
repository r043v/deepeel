> Contre-vérification par DeepSeek (27/12/2026), **non contrôlée ligne à ligne** : revérifier avant d'agir.
> Les phrases des manuels sont tronquées (dépôt public) ; voir le document et la page cités.

# Contre-vérification B — sections 8 à 13 de FIDELITE.fr.md

Périmètre : `memscan/docs/platform/saturn/FIDELITE.fr.md`, sections **8 (SCSP), 9 (68000 son), 10 (BIOS HLE), 11 (sauvegarde et cartouches), 12 (horloges et vidéo), 13 (écarts volontaires)**.  
Méthode : chaque entrée « partiel », « divergent », « absent », « non vérifiable » (ainsi que les affirmations « conforme » des entrées concernées) est découpée en défauts élémentaires numérotés. Chaque défaut porte : verdict, preuve code (fichier:ligne et lignes recopiées), preuve doc (manuel, page, phrase exacte), impact jeux du commerce, correction proposée (fichier/fonction, effort, dépendances, test) et risque (synchronisation références/TAS, écart volontaire Saturnus/Ymir). Aucun code n'a été modifié ; aucun émulateur, BIOS, jeu ou fenêtre n'a été lancé.

## Erreurs factuelles de l'audit relevées au passage (hors décompte des défauts)

- **Largeur HRESO et horloge 640** : l'audit (§8 à §13, renvoi au §2 et §12.1, §12.4, §14.1) annonce une largeur fausse à 352/640 et un 640 à 455 points. Le code décode bien HRESO : `saturn_vdp.c:1506-1508` `xs = (tvmd & 2) ? 2 : 1; width = ((tvmd & 1) ? 352 : 320) * xs` donne 320/352/640/704. Pour les cycles/ligne, `saturn_devices.c:14` teste `vdp2_regs[1] & 1`, soit HRESO0 : 320/640 = 427 points, 352/704 = 455 points. ST-013-R3 p. 37 (tableau des modes VDP1, colonne « VDP CLK (MHz) ») donne **26,8426/26,6564 MHz pour 320 ET 640**, **28,6364/28,4375 MHz pour 352 ET 704** ; ST-169 p. 3 dit de même « 320 mode » et « 352 mode ». Le groupement du code est donc conforme, et la phrase de l'audit « 640 (010, bit 0 = 0) reste à 1708 cycles alors que la table […]» inverse la table.
- **Fusion des sources SCILV 8-10 sur le bit 7** : présentée §8.3 et §13.1 comme un raccourci Saturnus s'écartant de ST-077 (« La doc ST-077 attribue un niveau distinct à chaque source »). C'est faux : ST-077 p. 98, Figure 4.65 et phrase « In the example of bit 7, timers B, C and MIDI output interr […]» documentent exactement ce groupement (bits pendants 7-10 sous le bit 7 de SCILV).
- **Constante d'horloge sonore** : l'audit (§12.1, §13.1) recopie le commentaire périmé `26.84659 MHz` de `saturn_m68k.c:353`. Le calcul `11289600 / 0.420092 = 26.874113 MHz` et `11289600 / 0.394240 = 28.636364 MHz` correspond exactement à ST-169 p. 3 (26,8741 / 28,6364 MHz). L'écart réel du modèle est dans les cycles par trame (voir 12-01a), pas dans ce ratio.
- **RESET n'est pas un NOP de 4 cycles** : l'audit §9.3 écrit « RESET `m68k_interp.h:223` est un NOP de 4 cycles ». `m68k_time.h:152` facture `case 0x4e70: return 132; /* RESET */` ; seule l'action périphérique est vide (`m68k_interp.h:223`). Voir 68000-07b.
- **TIMA=FF ne donne pas 256 échantillons** : l'audit §8.3 écrit « `TIMA=FF` donnerait 256 échantillons au lieu d'un seul ». Le compteur est `uint8_t` (`saturn.h:203` `uint8_t scsp[0x1000]`), donc `++0xFF == 0x00` déclenche l'IRQ au premier tick, pas au 256e. Voir SCSP-06b.
- **Table TL** : l'audit §8.1 décrit « TL 8 bits (atténuation 0,25 dB par pas) ». ST-077 p. 72 Table 4.18 donne des poids binaires de −48 à −0,4 dB (bit0 = −0,4 dB, bit7 = −48 dB, somme −95,7 dB), pas des pas uniformes de 0,25 dB. Le code (`tl_gain`, `saturn_scsp_sound.c:12-29`) applique bien ces poids binaires.
- **`$290 = 3`** : attribué par l'audit §10.1 à `saturn_hle_mem_seed` ; `saturn_hle_mem.c:206` écrit `0`, puis `saturn_hle_boot.c:20` écrit `3` seulement après lecture d'un en-tête de disque (`seed_header_fields`). Avec `saturn_hle_seed` seul, `$290` vaut 0 (comme documenté dans HLE.md).
- **Coûts d'écriture B-bus SH-2** : l'audit §13.1 cite « écritures 19/13/11/5 ». Le code (`sh2.c:467-471`) applique SCSP 19 (32 en mot long), VDP1 11, VDP2 5 ; le 13 est le coût mot SCU DMA vers SCSP (`saturn_devices.c:325`), pas une écriture B-bus SH-2.
- **Largeur de la zone d'aire du disque** : ST-040 p. 27 dit « Compatible Area Symbol (Start address: 40H) … Number of characters: 10 characters ». Les contrôles du HLE et `smpc_area_code` lisent 16 octets `$40-$4F` (`saturn_hle_sys.c:46`, `saturn_hle_profile.c:175`, `saturn_devices.c:1054`) ; l'audit §10.2/§12.3 présente ce balayage de 16 octets comme la zone documentée.
- **Citations de pages** : les fréquences PLL 320/352 sont dans ST-169 **p. 3** (Table 1.1, « The PLL oscillation frequency is in the 320 mode (NTSC: 26. […]»), pas p. 38-39. `ST-065-R1` est le manuel du **Sound Programming Debugger (SSBug)**, pas un « Sound User's Manual » ; la restriction TAS/RESET est bien à sa p. 45.

---

## Section 8 — SCSP

### 8.1 Slots et générateur de son

**SCSP-01a — La pile SOUS (`$100600-$10067F`) n'est pas exposée/relue dans les registres**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/saturn_scsp_sound.c:276-291` :
  `typedef struct { int16_t last[32][SATURN_SOUND_BLOCK + 1], prev[32][SATURN_SOUND_BLOCK + 1]; } SlotBlock;`
  `static inline const int16_t *sous_row(const SlotBlock *b, unsigned code, unsigned n) { const unsigned target = (n + code) & 31u; return code >= 0x1cu && code <= 0x3bu ? b->last[target] : b->prev[target]; }`
  La pile est purement interne (`b->last`/`b->prev`) ; aucune écriture dans `s->state.scsp[0x600..0x67f]` (recherche `0x600`/`0x67f` : aucune). `saturn_m68k.c:50` lit `s->state.scsp[x & 0xfffu]` pour les adresses `$100600-$10067F`, donc renvoie les octets stockés (0 ou écritures hôte) et non les sorties des slots. Une écriture hôte dans SOUS n'alimente pas `SlotBlock`.
- **PREUVE DOC** : ST-077-R2 p. 30, Figure 4.4 / Table 4.5 : « DIRECT SOUND SLOT DATA STACK (GENERATION A/B) "SOUS[15:0]" » ; p. 46 : « SOUS[15:0] (R/W) ; SOUnd Stack — This is a data buffer for […]» (et Figure 4.1 p. 24 : registres `100600H`-`10067FH`).
- **IMPACT** : faible. Les pilotes de jeux lisent rarement SOUS (diagnostic/moniteur) ; l'écriture hôte dans SOUS est encore plus rare. Le rendu interne FM n'est pas affecté puisqu'il utilise sa propre copie.
- **CORRECTION** : `saturn_scsp_sound.c` (`saturn_scsp_sound_render`, `slot_run`) : après chaque génération, recopier le dernier échantillon (et le précédent) dans `scsp[0x600 + n*2]` / `scsp[0x640 + n*2]`, et si l'hôte écrit SOUS, injecter dans `hist_last/hist_prev` (ou au minimum exposer la dernière valeur écrite par le slot). Effort S-M (≈30 lignes). Dépendance : convention d'ordre des deux générations à vérifier sur oracle. Test à écrire : jouer un slot, lire les deux mots SOUS au 68K, comparer aux sorties de `saturn_scsp_sound` ; écrire SOUS et vérifier la modulation.
- **RISQUE** : nul côté son tant que la lecture ne modifie pas le rendu ; peut changer le hash d'état (octets SCSP autrefois à 0) et donc les captures/TAS qui comparent l'état complet, pas l'audio.

**SCSP-01b — STWINH (bit SI) ignoré**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_scsp_sound.c:209` ne déclare pas de champ `stwinh` dans `SlotRegs` ; `slot_decode` (`saturn_scsp_sound.c:216-243`) ne lit que `sbctl`, `ssctl`, `lpctl`, `pcm8`, `eghold`, `lpslnk`, `sdir`, `mdl`, `mdxsl`, `mdysl`, LFO. `slot_run` écrit toujours `before[k + 1u] = last; out[k + 1u] = last = (int16_t)value;` (`l.360-361`), sans condition sur le bit SI (mot 0 bit 9, octet 0 bit 1).
- **PREUVE DOC** : ST-077-R2 p. 46 : « STWINH (R/W) ; STack Write INHibit — When this bit is “1B”, […]» ; Figure 4.28 p. 53 montre STWINH sur le chemin « SLOT OUTPUT → WRITE to SOUND STACK ».
- **IMPACT** : faible. Cas d'usage : inhiber l'écriture FM d'un slot (souvent pour un slot muet ou une rétroaction particulière) ; rare sur Saturn où le PCM domine.
- **CORRECTION** : `SlotRegs` + `slot_decode` lire `(sl[0] & 2) != 0` (bit9 du mot 0 = bit1 de l'octet 0) ; dans `slot_run`/`slot_steady`, si actif ne pas mettre à jour `last`/`prev` (conserver la génération précédente). Effort S (<15 lignes). Test : slot avec STWINH=1 modulé par un autre slot, vérifier que SOUS garde l'ancienne valeur.
- **RISQUE** : les programmes FM qui ne mettaient pas STWINH à 0 par défaut (registre laissé à 0 au reset, donc normalement 0) ne changent pas ; risque limité aux jeux écrivant STWINH=1 et attendant l'ancien comportement (plus permissif). TAS audio possible si un jeu utilise STWINH.

**SCSP-01c — « Débit exact de lecture à la limite de la RAM sonore » (partiel vague)**  
- **VERDICT : INCERTAIN**
- **PREUVE CODE** : `saturn_scsp_sound.c:188` `const uint32_t addr = (sa + (uint32_t)idx * (pcm8 ? 1u : 2u)) & 0x7ffffu;` ; `source_pcm` `l.253-268` borne le chemin rapide à `idx + 1 < lea` et lit `ram + (at & 0x7ffffu)` ; `slot_steady` `l.445-447` calcule `limit = (0x80000u - 2u - r->sa % 0x80000u) >> wide; if (limit) limit--; if (r->lea && r->lea - 1u < limit) limit = r->lea - 1u;`.
- **PREUVE DOC** : ST-077-R2 p. 37 : « SA[19:0] (R/W) ; Start Address — Specifies the waveform dat […]» ; p. 4 Figure 1.3 : RAM utilisable `000000H-07FFFFH`, extension `080000H-0FFFFFH` « Not installed. Access is Forbidden ». Le manuel ne décrit pas le comportement d’un compteur dépassant `$7FFFF` (wrap ou adressage interdit).
- **IMPACT** : faible/indéterminé ; seuls les échantillons qui bouclent ou débordent exactement au bord de la RAM sont concernés.
- **CORRECTION** : aucune tant que l’observation manque ; écrire un test comparant `source_pcm`/`slot_steady` à un oracle (Saturnus/Ymir) pour `sa` proche de `$7FFFF`, `lea=0` et `lea` au-delà de `$7FFFF`. Effort S (test seul), dépendance oracle.
- **RISQUE** : modifier le wrap pourrait casser des banques valides qui s’appuient sur l’alias; ne rien changer sans mesure.

**SCSP-02a — Tables de temps d’enveloppe EG présentées comme documentées / mesures Saturnus**  
- **VERDICT : INCERTAIN**
- **PREUVE CODE** : `saturn_scsp_sound.c:46-64` : commentaire « Sega’s table for the AICA, whose envelope generator is the […]» suivi de `#define EG_RATES(X) X(8100.0,118200.0) …` et `eg_rise`/`eg_fall`. Aucune référence ST-077 dans ce bloc ; seule la table TL (`l.10-11`) cite ST-077 Table 4.18.
- **PREUVE DOC** : ST-077-R2 p. 41-42 : « AR[4:0] … When “AR”=“00H”, the change volume (level attenua […]» et p. 42 pour D1R/D2R/RR : le manuel donne les bornes min/max mais **aucune table numérique de temps** en ms. La table AICA n’est dans aucun fichier du dossier `sega-docs-txt` (recherche `8100`, `118200`, `AEG transition` : rien).
- **IMPACT** : faible/moyen sur les durées d’enveloppe (musique, sons courts) ; impossible de quantifier l’écart sans la source AICA.
- **CORRECTION** : documenter la source exacte (manuel AICA/SCSP hors dossier) ou remplacer le commentaire « Sega’s table » par « table AICA hors dossier » ; ajouter un test de durées par rate mesurées sur oracle si disponible. Effort S (doc) / M (validation). Dépendance : manuel AICA.
- **RISQUE** : changer les tables modifierait toutes les enveloppes et l’audio/TAS ; ne pas toucher sans oracle.

**SCSP-02b — Changement de KRS/OCT pendant une enveloppe non testé**  
- **VERDICT : INCERTAIN**
- **PREUVE CODE** : `saturn_scsp_sound.c:550` : `if (!decoded[n].valid || memcmp(decoded[n].bytes, sl, sizeof decoded[n].bytes)) slot_decode(&decoded[n], sl);` ; `slot_decode` recalcule `attack/decay1/decay2/release` depuis KRS/OCT/FNS courants (`l.222-235`) à chaque changement d’octet ; l’état `eg_atten/eg_frac/eg_state` n’est pas réinitialisé.
- **PREUVE DOC** : ST-077-R2 p. 42-43 décrit KRS et les transitions mais pas l’effet d’une écriture de KRS/OCT en cours d’enveloppe ; aucune phrase sur le recalcul des taux en cours de segment.
- **IMPACT** : faible (changement de pitch/octave en cours de note rare ; les pilotes écrivent plutôt FNS/OCT entre deux notes).
- **CORRECTION** : test dédié écrivant OCT/FNS pendant attack et decay1, comparé à un oracle ; aucun changement de code proposé sans preuve doc/oracle. Effort S (test).
- **RISQUE** : faible ; modifier le moment d’application pourrait décaler les enveloppes des jeux qui font des glissandos.

### 8.2 DSP interne

**SCSP-04a — `mdec_ct` « non initialisé, décrémente indéfiniment »**  
- **VERDICT : RÉFUTÉ** (l’audit confond un compteur interne nommé `mdec_ct` avec un MDEC documenté ; le comportement correspond au pointeur tournant de TEMP)
- **PREUVE CODE** : `saturn_scsp_dsp.c:9-12` : `void saturn_scsp_dsp_reset(SaturnScspDsp *d) { if (d) memset(d, 0, sizeof *d); }` ; `saturn_scsp_dsp.c:76` et `saturn_scsp_dsp_ops.h:201` : `d->mdec_ct--;` une fois par échantillon dans les deux chemins (programme ou non), et `saturn_scsp_dsp_ops.h:132,153,165,172` : `r->count = (uint32_t)d->mdec_ct; ... d->temp[(o.tra + r->count) & 0x7fu] ... (word + r->count)`. Le rôle utile est le compteur modulo 128.
- **PREUVE DOC** : ST-077-R2 p. 107, §5.2 : « TEMP[23:0] (R/W) ; TEMPorary register — Represents the DSP […]» Aucun registre « MDEC » n’existe dans la carte des registres p. 24-33.
- **IMPACT** : nul. Un dépassement signé (`int32_t`) n’arrive qu’après 2^31 échantillons (≈13,5 h continues à 44,1 kHz), et seuls les 7 bits bas sont utilisés.
- **CORRECTION** : optionnelle, cosmetique/robustesse : `mdec_ct` en `uint32_t` (comportement identique modulo 128, suppression de l’UB signée). Effort S. Test : vérifier que `(uint32_t)count & 0x7f` décale bien TEMP/MEMS d’un mot par échantillon.
- **RISQUE** : nul (changement de type sans effet sur les 7 bits bas).

**SCSP-04b — TEMP/MEMS/MIXS non exposés par les ports hôte `$100C00-$100EBF`**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_scsp_dsp_ops.h:133-136` lit l’état interne `d->mems`, `d->mixs`, `d->exts` ; `dsp_end` `l.199-210` n’écrit dans `r->regs` que `EFREG` (`0xec0`) et `EXTS` (`0xee0`) ; aucun miroir de `d->temp` (`128×int32_t`), `d->mems` (`32` entrées), `d->mixs` (`16` entrées). Côté bus, `saturn_m68k.c:50,66,83` ne fait que lire/écrire `s->state.scsp[0x1000]` ; une écriture hôte dans `$100C00` reste donc dans `scsp[]` sans atteindre `d->temp`, et une lecture hôte de `$100EC0`-`$100EBF` ne voit pas l’état DSP. Seuls EFREG/EXTS sont synchronisés (`dsp_end`, `l.203-210`).
- **PREUVE DOC** : ST-077-R2 p. 33, Figure 4.7 et Table 4.8 : « 100C00H … TEMP[7:0] / WORK BUFFER 00 TEMP[23:8] … 100DFFH », « 100E00H … SOUND MEMORY 00 MEMS[23:8] … 100E7FH », « 100E80H … MIX SOUND SLOT DATA STACK 00 MIXS[19:4] … 100EBFH », puis EFREG/EXTS ; p. 107 : TEMP, MIXS, MEMS, EFREG sont « (R/W) » ; p. 3 : « the main system can access the memory and registers control […]».
- **IMPACT** : faible à moyen. Les pilotes DSP écrivent surtout COEF/MPRO/MADRS/EFREG ; un jeu ou un pilote qui précharge TEMP/MEMS/MIXS ou les relit (initialisation d’effet, debug, reprise d’état) obtient un état faux. Les jeux qui ne les touchent pas ne voient rien.
- **CORRECTION** : `saturn_m68k.c`/`saturn_bus.c` (accès hôte SCSP) et `saturn_scsp_dsp_ops.h` : router les lectures/écritures de `$100C00-$100EBF` vers `d->temp`/`d->mems`/`d->mixs` (conversion 24/20 bits, mots 16 bits par paires comme la carte), ou au minimum recopier ces zones dans `scsp[]` après chaque `dsp_end`/`dsp_begin`. Effort M (≈60-80 lignes si conversion exacte). Dépendance : format exact des mots 24 bits de TEMP/MEMS (Figure 4.7 : deux mots de 16 bits par entrée). Test : écrire TEMP[0] via le 68K, lire dans `d->temp`, faire un programme `TWT` puis relire ; lire MIXS après mixage.
- **RISQUE** : si des jeux écrivent ces zones en supposant qu’elles sont ignorées, l’audio change (fidélité accrue mais TAS/audio hash différents). Les lectures d’état (dumps) changent aussi.

**SCSP-05a — Saturation de MIXS alors que le manuel dit « aucune protection de débordement »**  
- **VERDICT : CONFIRMÉ** (contradiction littérale avec la doc ; comportement matériel exact en débordement non décrit)
- **PREUVE CODE** : `saturn_scsp_dsp.c:21-25` :
  `int32_t sum = mixs[k][sel] + (sample[k] * (1 << mxl)) / 128 * 16;`
  `if (sum > 0x7ffff) sum = 0x7ffff; if (sum < -0x80000) sum = -0x80000; mixs[k][sel] = sum;`
- **PREUVE DOC** : ST-077-R2 p. 85 : « The mix stack (“MIXS”) finds the total of the input for all […]»
- **IMPACT** : faible. Le manuel impose de ne pas dépasser 0 dB ; seuls des mixes hors spécification (plusieurs slots à IMXL=7) diffèrent (saturation au lieu de débordement). Le comportement matériel exact (wrap 20 bits ou autre) n’est pas documenté.
- **CORRECTION** : `saturn_scsp_dsp_add_mix` : remplacer le clamp par une arithmétique 20 bits modulo (ou ce que confirme l’oracle) ; effort S. Dépendance : mesure oracle pour savoir si wrap ou saturation matérielle. Test : deux slots à IMXL 7 additionnés, comparer `mixs` à l’oracle.
- **RISQUE** : uniquement les jeux qui saturent MIXS ; le son peut devenir plus dur/bruité (comme le matériel) ; TAS audio si un jeu concerné.

**SCSP-05b — Arrondi/division entière de MIXS « approximatif »**  
- **VERDICT : INCERTAIN**
- **PREUVE CODE** : `saturn_scsp_dsp.c:22` : `(sample[k] * (1 << mxl)) / 128 * 16` (division entière tronquée vers zéro, puis ×16).
- **PREUVE DOC** : ST-077-R2 p. 83 Table 4.25 et p. 85 Table 4.26 ne donnent que les niveaux/magnifications (X0.015625, X0.031250, …, X1.000000) ; aucune règle d’arrondi ni d’ordre des opérations n’est spécifiée.
- **IMPACT** : très faible (différences d’1 LSB sur des niveaux intermédiaires) ; inaudible en pratique.
- **CORRECTION** : aucune sans oracle ; si un écart est mesuré, aligner l’ordre sur `(sample * (1<<mxl)) << 4 >> 7` ou table. Effort S.
- **RISQUE** : modifier l’arrondi peut changer les hashes audio sans gain perceptible.

**SCSP-05c — Décodage ISEL/IMXL décalé d’un bit (DÉFAUT OMIS PAR L’AUDIT, qui déclare le routage « conforme »)**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/saturn_m68k.c:308-310` :
  `/* DSP input mixer: slot register $15 ISEL[3:0] / IMXL[6:4]. */`
  `const unsigned imxl = (sl[0x15] >> 4) & 7u;`
  `if (imxl) saturn_scsp_dsp_add_mix(mixs, sl[0x15] & 0x0fu, voice[n], imxl, count);`
  Le registre mot à `$14/$15` est décodé ici avec IMXL sur les bits 6..4 et ISEL sur 3..0. `SlotRegs`/`slot_decode` ne le décodent pas.
- **PREUVE DOC** : ST-077-R2 p. 25, Figure 4.2 « Individual Slot Control Register » (ligne avant `18H`, registre à `14H`) : neuf cases tiret (bits 15..7), puis `ISEL[3:0]` sur 4 cases (bits 6..3) et `IMXL[2:0]` sur 3 cases (bits 2..0) ; p. 85 : « ISEL[3:0] … Designates the mix stack number for each slot » et « IMXL[2:0] … Designates the mix stack input level by slot ». Le bit 7 est inutilisé, IMXL est bien dans les 3 bits de poids faible.
- **IMPACT** : **élevé/moyen**. Pour le cas standard d’un pilote réel (`ISEL=0`, `IMXL=7`, octet écrit `$07`), le code calcule `imxl = (0x07 >> 4) & 7 = 0` et n’envoie **rien** au DSP : toutes les réverbérations/effets des jeux utilisant le routage SCSP normal sont silencieux ou faux. Pour `ISEL=15, IMXL=7` (`$7F`) le décodage tombe juste par coïncidence (d’où le test actuel qui passe) ; pour `ISEL=15, IMXL=6` le test écrit `$6F` (encodage faux) alors que la valeur matérielle serait `$7E`. Les tests `test_saturn_scsp_dsp.c:63,92` codent donc l’erreur.
- **CORRECTION** : `saturn_m68k.c:308-310` : remplacer par `const unsigned imxl = sl[0x15] & 7u; const unsigned isel = (sl[0x15] >> 3) & 0x0fu;` et mettre à jour les commentaires ; corriger `memscan/tests/test_saturn_scsp_dsp.c` (`0x7f` reste valide pour 15/7 ; remplacer `0x6f` par `0x7e` pour ISEL15/IMXL6, ajouter le cas ISEL0/IMXL7 `0x07`). Effort S (<10 lignes + test).
- **RISQUE** : **élevé sur l’audio/TAS** : tous les jeux dont le driver envoie des slots au DSP changeront de son (c’est la correction de fidélité) ; les films TAS synchronisés sur ce mixage/audio hash peuvent diverger ; à valider sur la référence audio avant intégration.

**SCSP-05d — DAC18B ignoré (sortie toujours 16 bits)**  
- **VERDICT : SANS OBJET** (configuration Saturn fixe : DAC 16 bits)
- **PREUVE CODE** : `saturn_m68k.c:325-329` applique `volume = scsp[0x401] & 15`, `clip_pcm` sur 16 bits, `audio(... int16_t)` ; aucun test de `scsp[0x400]` bit 5 (DAC18B).
- **PREUVE DOC** : ST-077-R2 p. 88 : « DAC18B[3:0] (W) … When setting the digital output as 18bit […]» ; p. 5 : « Before downloading anything, make sure to set MEM4MB bit to 1 and DAC18B bit to 0 ». Le Saturn est câblé sur un DAC 16 bits (Figure 4.57 « 16bit format »).
- **IMPACT** : nul sur console réelle ; un jeu écrivant 1 sortirait hors spec.
- **CORRECTION** : aucune fonctionnelle nécessaire ; éventuellement conserver le bit pour lecture/trace. Test : vérifier que `$100400` bit5 est mémorisé et sans effet.
- **RISQUE** : nul.

**SCSP-05e — MEM4MB ignoré (RAM son toujours 512 Kio)**  
- **VERDICT : SANS OBJET** (le Saturn a toujours 4 Mbit de DRAM son ; le bit doit être mis à 1 au démarrage)
- **PREUVE CODE** : `saturn.h:203` `uint8_t sound[0x80000], scsp[0x1000];` ; `saturn_m68k.c:66` mappe `$000000-$0FFFFF` sur `sound[x & 0x7ffff]` ; aucun usage de `scsp[0x400]` bit 6 (M4).
- **PREUVE DOC** : ST-077-R2 p. 2 : « The sound memory is connected directly to the SCSP. It has […]» ; p. 5 : « Before downloading anything, make sure to set MEM4MB bit to […]» ; p. 89 Table 4.32 distingue les configurations 1 Mbit/4 Mbit de la puce SCSP générique, pas une option du Saturn.
- **IMPACT** : nul pour un logiciel conforme (qui écrit 1) ; un accès `$080000-$0FFFFF` est déjà traité en 68000-04a (miroir vs interdit).
- **CORRECTION** : aucune ; éventuellement mémoriser le bit et documenter qu’il n’a pas d’effet sur Saturn. Test : lecture/écriture du bit sans changement de carte mémoire.
- **RISQUE** : nul.

### 8.3 Timers, interruptions, MIDI, DMA, mixage final

**SCSP-06a — Interruption de timer levée au débordement FF→00 au lieu de l'atteinte de FFH (un tick de retard)**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/saturn_m68k.c:419-428` :
  `const unsigned r = 0x418u + 2 * t, ctl = s->state.scsp[r] & 7u;`
  `if (++s->state.snd.timer_div[t] < (1u << ctl)) continue;`
  `s->state.snd.timer_div[t] = 0;`
  `if (++s->state.scsp[r + 1] == 0) { ... set16(s, 0x420, ... | 1u << (6 + t)); set16(s, 0x42c, ... | 1u << (6 + t)); }`
  La comparaison se fait après incrément sur le retour à 0, donc au tick `FF→00`.
- **PREUVE DOC** : ST-077-R2 p. 94 : « Interrupt Time = {255 (FFH) – TIMA (B, C) settings} X count […]» et « TIMA[7:0] (W) … This timer is an up counter. When all of th […]» Ex. TIMA=FE : (255−254)=1 cycle ; le code attend FE→FF (1 tick) puis FF→00 (2e tick) = 2 ticks.
- **IMPACT** : moyen. Décalage systématique d’un cycle de compteur (1 échantillon à TACTL=0, jusqu’à 128 échantillons ≈2,9 ms à TACTL=7) pour toutes les échéances de timers ; les pilotes qui reprogramment un timer à une échéance musicale sont décalés d’un tick ; l’écart est constant mais faux au bit près.
- **CORRECTION** : `saturn_m68k.c:423` : détecter l’atteinte de `0xFF` (`if (v == 0xFF) raise`), en laissant le compteur éventuellement passer à 0 au tick suivant ; pour un timer écrit à `0xFF`, déclencher immédiatement (0 cycle selon la formule) ou au tick suivant selon l’oracle. Effort S (<10 lignes). Test : TACTL=0, TIMA=FE, vérifier SCIPD bit6/MCIPD bit6 après 1 échantillon (et TIMA=00 après 255) ; TIMA=FF.
- **RISQUE** : moyen à élevé sur la synchronisation son/TAS : toutes les échéances de timers avancent d’un tick ; l’audio et les traces IRQ changent ; les films TAS calés sur Saturnus (qui a peut-être le même décalage) peuvent diverger. Vérifier d’abord le comportement Saturnus/Ymir.

**SCSP-06b — « TIMA=FF donnerait 256 échantillons au lieu d'un seul »**  
- **VERDICT : RÉFUTÉ** (erreur de l’audit sur le nombre)
- **PREUVE CODE** : `saturn.h:203` `uint8_t sound[0x80000], scsp[0x1000];` ; `saturn_m68k.c:423` `if (++s->state.scsp[r + 1] == 0)` : depuis `0xFF`, `++` donne `0x00` et la condition est vraie au **premier** tick ; il n’y a jamais 256 échantillons. L’écart réel est 1 tick (code) contre 0 cycle au sens de la formule `255−255=0` (ou déclenchement immédiat à l’écriture).
- **PREUVE DOC** : ST-077-R2 p. 94, tableau 4.37 : le temps le plus court listé est pour « TIMA=TIMB=TIMC=FEH » (22,6757 µs à TACTL=0) ; la formule `(255 − TIMA) × cycle` donne 0 pour FFH ; « When the count reaches FFH, an interrupt is sent ».
- **IMPACT** : nul pour le défaut tel que formulé par l’audit ; le vrai cas FF est inclus dans SCSP-06a.
- **CORRECTION** : aucune correction « 256 » ; voir SCSP-06a. Test : écrire FF, vérifier le nombre de ticks avant l’IRQ (0 ou 1 selon oracle, jamais 256).
- **RISQUE** : aucun.

**SCSP-06c — Les registres write-only renvoient la valeur écrite au lieu de 0**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `m68k.c:50` lecture générique `x < 0x101000u ? s->state.scsp[x & 0xfffu] : 0` sans masque ; `m68k.c:67-74` écrit `s->state.scsp[r] = b;` pour `TACTL/TIMA/...` (0x418-0x41D), `SCIRE` (0x422-3), `MCIRE` (0x42E-F), `SCILV0-2` (0x424-9) etc. Seule exception : `SCSP` bits particuliers. Relire `$100418` ou `$100419` renvoie donc l’octet écrit.
- **PREUVE DOC** : ST-077-R2 p. 35 : « When reading data from the write only register (bit), that […]» ; p. 92-94 : TACTL/TBCTL/TCCTL, TIMA/TIMB/TIMC sont « (W) » ; p. 96-99 : SCIRE/MCIRE et SCILV0-2 sont W.
- **IMPACT** : faible. Les pilotes conformes ne lisent pas les registres W ; seuls les diagnostics/tests matériels ou un code bugué peuvent voir un écart. Aucune écriture de jeu valide ne devrait dépendre de la relecture.
- **CORRECTION** : `m68k.c:50` (et le chemin SH-2 `saturn_bus.c` pour les mêmes adresses) : retourner 0 pour les registres W (TACTL/TBCTL/TCCTL, TIMA/B/C, SCIRE, MCIRE, SCILV0-2, MVOL, DAC18B, MEM4MB, MSLC, MOBUF, DGATE/DDIR/DEXE/DMEA/DRGA/DTLG) ; attention aux bits R/W des mots mixtes (`SCIEB`, `SCIPD` bit5, etc.). Effort S/M (table de masques). Test : écrire `$20` dans TIMA puis lire `$100418-$10041F`, attendre 0 ; relire SCIEB/SCIPD pour non-régression.
- **RISQUE** : faible ; des traces/dumps changent ; si un pilote lit par erreur ces registres pour se synchroniser, son comportement change (mais il est hors spec).

**SCSP-07a — Repli des sources d'interruption 8-10 sur le niveau de la source 7 présenté comme un écart Saturnus**  
- **VERDICT : RÉFUTÉ** (la doc ST-077 spécifie ce groupement ; le code est conforme)
- **PREUVE CODE** : `saturn_m68k.c:102-109` : `uint32_t pend = reg16(s, 0x420) & reg16(s, 0x41e) & 0x7ffu; if (pend & ~0xffu) pend = (pend & 0xffu) | 0x80u;` puis boucle sur `src < 8`.
- **PREUVE DOC** : ST-077-R2 p. 98, Figure 4.64/4.65 et phrase : « In the example of bit 7, timers B, C and MIDI output interr […]» La Figure 4.65 intitule la rangée bit 7 « Timer B, C & MIDI-OUT & 1Fs » (c.-à-d. les bits pendants 7 à 10) ; SCILV0-2 n’ont que 8 bits (b0-b7). Table 4.38 p. 98 : bits pendants 6=timer A, 7=timer B, 8=timer C, 9=MIDI out, 10=1 sample.
- **IMPACT** : nul ; le regroupement est le comportement documenté. Le commentaire du code qui attribue « Saturnus scsp.inc » est trompeur mais sans effet.
- **CORRECTION** : corriger le commentaire `saturn_m68k.c:100` pour citer ST-077 p. 98 ; aucun changement de comportement. Effort S (commentaire). Test : programmer SCILV bit7 à un niveau N et vérifier que les IRQ timer B, timer C, MIDI out (si générée) et sample sortent au niveau N (déjà couvert indirectement).
- **RISQUE** : nul.

**SCSP-07b — Bit d'interruption MIDI (pending bit 9) jamais généré**  
- **VERDICT : CONFIRMÉ (mais impact nul)** 
- **PREUVE CODE** : recherche `0x200`/bit 9 dans `saturn_m68k.c` et `saturn_scsp_sound.c` : seuls les bits 6-8 (timers) et 10 (sample) sont posés (`saturn_m68k.c:417-418,426-427`) ; aucun état MIDI n’existe dans `SaturnState` (`saturn.h` : pas de FIFO MIDI). Les octets `MIBUF/MOBUF` sont seulement des cases de `scsp[]`.
- **PREUVE DOC** : ST-077-R2 p. 89 : « The SCSP has a 31.25Kbps transfer rate MIDI serial interfac […]» ; p. 90-91 : « MIBUF[7:0] (R) », « MOFULL/MOEMP… », « When all 4 bytes of the MIDI-IN buffer is completely full … MIFULL… » ; p. 95-98 Table 4.38 : bit 9 = « Applicable to the MIDI output interrupt — An interrupt requ […]».
- **IMPACT** : nul en jeu commercial : sans circuit/connecteur MIDI, aucun jeu ne peut recevoir/émettre de MIDI ; un jeu qui sonderait MOEMP pour initialiser un port MIDI resterait bloqué si le bit n’est pas à 1, mais un tel jeu serait hors matériel Saturn.
- **CORRECTION** : optionnelle ; si on veut le modèle complet, initialiser les drapeaux FIFO (`MIEMP=1`, `MOEMP=1`, `MIFULL=0`, `MOFULL=0`, `MIOVF=0`) et générer/canceller les IRQ bits 3 (MIDI in) et 9 (MIDI out) sur les lectures/écritures de MIBUF/MOBUF ; sans liaison série externe, aucun octet ne sort/entre. Effort S-M (≈40 lignes). Test : au reset, lire `$100400`: bits MIEMP/MOEMP à 1 ; écrire 4 octets MOBUF, vérifier MOFULL puis MOEMP et l’IRQ bit9.
- **RISQUE** : faible ; changer les bits de `$100400` au reset peut modifier l’état lu par le pilote son s’il teste ces bits (rare), et les hashes d’état ; TAS uniquement si un jeu lit `$100400`.

**SCSP-07c — Écriture de MCIPD bit 5 par le 68000 cassée (DÉFAUT OMIS PAR L’AUDIT)**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_m68k.c:79-81` :
  `} else if (r == 0x42cu || r == 0x42du) {`
  `    // MCIPD: the 68K sets bit 5 to call the SH-2`
  `    if (r == 0x42du) s->state.scsp[r] |= (uint8_t)(b & 0x20u);`
  Or `MCIPD` est un mot big-endian à `$10042C` : l’octet de poids fort est `$10042C`, l’octet bas `$10042D`. Le bit 5 est dans `$10042C` (`b & 0x20`). Le code ne teste que `r == 0x42D` (octet bas) : écrire `$20` à `$10042C` est ignoré, écrire `$20` à `$10042D` met le bit 13 (hors masque `0x7ff`). Le 68K ne peut donc pas lever l’IRQ SH-2 par MCIPD bit5. (SCIPD bit5, lui, est correct : `r == 0x420`, `b & 0x20`.)
- **PREUVE DOC** : ST-077-R2 p. 96 : « MCIPD[10:0] (R) ; Main-Cpu Interrupt PenDing — … Only bit 5 […]» ; Figure 4.3 p. 28 : MCIPD `10042CH-10042DH` ; Figure 4.63 p. 97 : bit 5 = « CPU Interrupt » (interruption manuelle vers l’autre CPU).
- **IMPACT** : moyen/faible. Les pilotes son qui signalent au SH-2 un événement par l’interruption logicielle bit 5 (au lieu d’un drapeau en RAM) ne réveillent jamais le SH-2 ; si le SH-2 attend cette IRQ, gel possible. Beaucoup de jeux communiquent par boîte aux lettres mémoire, d’où l’impact limité.
- **CORRECTION** : `saturn_m68k.c:79-81` : pour `r == 0x420/0x421` (SCIPD) et `r == 0x42C/0x42D` (MCIPD), écrire le bit 5 dans l’octet **haut** (`$10042C` : `scsp[0x42c] |= b & 0x20`) et ne rien faire sur l’octet bas. Effort S (5 lignes). Test : le 68K écrit `$0020` à `$10042C`, vérifier `MCIPD bit5` et l’IRQ source 6 côté SH-2 ; écrire `$20` à `$10042D` ne doit rien changer.
- **RISQUE** : faible ; améliore les pilotes qui utilisent cette IRQ ; peut changer la synchronisation d’un jeu si son pilote attendait l’ancien comportement (très improbable) ; TAS si IRQ apparaît là où elle était absente.

**SCSP-07d — Écritures SH-2 des registres d'interruption SCSP non filtrées (DÉFAUT OMIS PAR L’AUDIT)**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `sh2.c:1245-1250` ne traite spécialement que `MCIRE` (`0x05b0042e`) et les timers (`0x05b00418-1d`) ; pour tout autre registre SCSP, l’écriture passe par `saturn_poke_wide`/`store_bytes` génériques (`sh2.c:1228-1254`, `saturn_bus.c:381-425`) sans masque des bits read-only. `SCIPD`/`MCIPD` à `$05B00420/$05B0042C` peuvent donc être écrasés intégralement par le SH-2 (bits 6-10 perdus, bit5 non traité comme une requête propre). Côté 68K, la lecture/écriture de SCIPD/MCIPD a le traitement décrit en SCSP-07c (mais incomplet).
- **PREUVE DOC** : ST-077-R2 p. 96-97 : « SCIPD[10:0] … Only bit 5 can be read or written; all others […]» ; « MCIPD[10:0] … Only bit 5 can be read or written; all others are read only. » ; p. 3 : la carte des registres SCSP est accessible au CPU principal.
- **IMPACT** : faible à moyen ; la plupart des jeux passent par le 68000 pour les registres SCSP (le SH-2 écrit surtout dans la RAM son et la boîte aux lettres), mais un jeu/outil qui écrit MCIPD/SCIPD depuis le SH-2 perd les bits pendants des timers/sample (IRQ manquées ou fantômes).
- **CORRECTION** : router les accès SCSP du SH-2 vers un handler commun (masque W/R, bit5 W1S des deux côtés, KYONEX/KYONB et CMD SCSP) dans `saturn_bus.c`/`sh2.c` ; effort M (≈50 lignes). Test : SH-2 écrit `$0020` dans `SCIPD`, vérifier IRQ côté 68K et conservation des bits pendants 6-10 ; écrire `$FFFF` dans `SCIPD` ne doit pas armer les bits read-only.
- **RISQUE** : si un pilote écrit large dans SCIPD/MCIPD sans masque, son comportement deviendra plus conforme mais changera ; TAS IRQ possible.

**SCSP-08a — MIDI (MIBUF/MOBUF, drapeaux, liaison 31,25 kbit/s) absent**  
- **VERDICT : CONFIRMÉ (impact nul, absence matérielle documentée)**
- **PREUVE CODE** : `saturn.h:203` ne stocke que `scsp[0x1000]` ; `saturn_m68k.c:82-83` écrit les octets à `$100400-$10040F` sans logique FIFO ; aucun drapeau MIOVF/MIFULL/MIEMP/MOFULL/MOEMP, aucune liaison série. (Voir SCSP-07b.)
- **PREUVE DOC** : ST-077-R2 p. 89 : « The SCSP has a 31.25Kbps transfer rate MIDI serial interfac […]» ; p. 27 et p. 32-33 : buffers 4 octets, drapeaux ; p. 90-91 : MIBUF/MOBUF, MIOVF/MIFULL/MIEMP/MOFULL/MOEMP.
- **IMPACT** : nul en jeu (matériel non câblé sur la console).
- **CORRECTION** : voir SCSP-07b (drapeaux + FIFO factices), effort S-M ; aucune liaison série nécessaire. Test : lecture/écriture des drapeaux.
- **RISQUE** : nul en pratique ; hash d’état SCSP modifié.

**SCSP-09a — DMA interne du SCSP absent (DGATE/DDIR/DEXE/DMEA/DRGA/DTLG, zéro-fill, IRQ bit 4)**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_m68k.c:67-83` stocke les octets `$100410-$417` dans `scsp[]` sans déclencher de transfert ; aucune occurrence de `DEXE`, `DGATE`, `DMEA`, `DRGA`, `DTLG` dans le runtime (hors commentaires). Aucun moteur DMA SCSP ni IRQ bit 4 (`0x10`).
- **PREUVE DOC** : ST-077-R2 p. 100-103, §4.4 « DMA Transfer Register » : « The DMA inside the SCSP can only transfer between the SCSP […]», `DGATE (R/W)` : « It can freely initialize the areas in the sound memory and […]», `DDIR`, `DEXE (R/W)` : « When this bit is “1”, the DMA transfer starts », `DMEA`, `DRGA`, `DTLG` ; p. 98 Table 4.38 bit 4 : « DMA transfer end interrupt ».
- **IMPACT** : faible/moyen. La plupart des jeux chargent la RAM son par le 68000 ou le SCU DMA (le manuel p. 101 note aussi que le DMA SCSP ralentit les CPU). Un pilote qui utilise DEXE pour effacer/initialiser la RAM son ou transférer des banques verrait la requête ignorée (pas de transfert, pas d’IRQ de fin → attente infinie possible).
- **CORRECTION** : implémenter dans `saturn_m68k.c` (ou un fichier dédié) un moteur word-à-word entre `sound[]` et `scsp[]` selon `DMEA/DRGA/DTLG`, respectant `DDIR`, `DGATE` (zéro avant/après), relance par `DEXE`, et posant SCIPD/MCIPD bit 4 à la fin ; effort L (≈120-180 lignes + masques DTLG 12 bits, 3812 octets max). Dépendance : timing du DMA (ralentissement CPU, p. 101) et priorité mémoire p. 20-21. Test : effacer une zone de RAM son via DGATE+DEXE+DMEA/DTLG, vérifier l’IRQ bit4 et le contenu ; copier un bloc registre→RAM et RAM→registre.
- **RISQUE** : moyen ; ajoute des transferts et des IRQ qui peuvent changer la synchronisation audio/TAS des jeux qui écrivaient DEXE en l’ignorant jusqu’ici (s’ils attendaient l’IRQ, ils débloquent ; sinon le contenu change).

**SCSP-10a — MVOL linéaire 0-15 (la doc ne tabule pas la courbe)**  
- **VERDICT : INCERTAIN** (le manuel ne donne pas de table ; rien ne permet de qualifier un écart)
- **PREUVE CODE** : `saturn_m68k.c:325-327` : `const int volume = s->state.scsp[0x401] & 15u; ... int l = clip_pcm(left[k] * volume / 15), r = clip_pcm(right[k] * volume / 15);`
- **PREUVE DOC** : ST-077-R2 p. 88 : « MVOL[3:0] (W) ; Master VOLume — Represents the master volum […]» (aucune table) ; ST-135-R4 p. 11 (data type `SndTlVl`) : « 0 ~ 15 … 0 is OFF, 15 is the maximum ». Aucune loi dB/linéaire n’est donnée.
- **IMPACT** : indéterminé, probablement faible (niveau global ; l’oreille perçoit surtout aux volumes intermédiaires).
- **CORRECTION** : aucune sans mesure oracle ; si Saturnus/Ymir donnent une table, l’ajouter dans `saturn_m68k.c` (fonction `gain_mvol`) et tester les 16 pas. Effort S (table).
- **RISQUE** : modifier la courbe change tous les niveaux et les hashes audio/TAS.

**Constat SCSP-10b — DAC18B, MEM4MB, STWINH cités dans le mixage final**  
- **CONSTAT** : voir SCSP-05d (DAC18B, SANS OBJET), SCSP-05e (MEM4MB, SANS OBJET), SCSP-01b (STWINH, CONFIRMÉ). Aucun défaut supplémentaire dans `mix_block` : les niveaux DISDL/EFSDL (atténuation par pas de 6 dB) et les pans 31 crans (`pan_gain`, `saturn_m68k.c:238-241`, `mix_block` l.272-281) suivent ST-077 p. 86-87 Tableaux 4.27-4.30 ; `MSLC/CA` (`saturn_m68k.c:42-46`) est conforme à ST-077 p. 88 (MSLC bits 4:0, CA bits 3:0 en unités de 4096 échantillons, Figure 4.3 p. 28 vérifiée) ; le clip après MVOL est cohérent avec la remarque p. 88 (« lowering the MVOL for an output that has overflowed to a lo […]»).

---

## Section 9 — 68000 son

### 9.1 Cœur, instructions et exceptions

**68000-01a — Exception 2 (bus error / access fault) jamais produite**  
- **VERDICT : CONFIRMÉ** (fait établi ; aucun source de BERR documentée sur Saturn, impact pratique nul)
- **PREUVE CODE** : aucun appel `m68k_exception(m, 2, ...)` dans `targets/m68k/runtime` (recherche `m68k_exception` : seuls vecteurs 4, 5, 6, 7, 11, 32+n dans `m68k_interp.h:113,234,244,271`, `m68k_ops.h:277,286`). `sat68k_bus_read`/`write` (`saturn_m68k.c:23-96`) ne lèvent jamais `m->fault` ni d’exception pour adresse invalide ; `$101000+` renvoie 0.
- **PREUVE DOC** : ST-077-R2 p. 7, Table 1.2 « Sound CPU Interrupt Vector Table » : vecteur 2, adresse `000008H` « Bus error » ; M68000PRM Table B-1 p. B-2 : vecteur 2 `008` « Access Fault ». La doc Saturn ne décrit aucune source de bus error pour le 68EC000 (le manuel dit seulement « Access is Forbidden » pour la zone d’extension, p. 4).
- **IMPACT** : nul/faible. Un driver valide n’accède pas à une zone fautive et ne traite pas le vecteur 2 ; seuls des codes de test matériel ou des accès volontairement interdits seraient concernés. Le vrai écart observable sur ces accès est le miroir `$080000-$0FFFFF` (68000-04a).
- **CORRECTION** : si l’on veut modéliser BERR sur la zone interdite/registres hors carte, ajouter `m->fault` + `m68k_exception(2)` avec trame d’erreur (7 mots, Figure B-2 M68000PRM) ; effort M (bus + trame). Dépendance : savoir quelle plage déclenche BERR sur Saturn (non documenté). Test : accès à `$080000`, `$101000`, `$800000` et vérifier PC/SR empilés.
- **RISQUE** : moyen si un jeu accède par erreur à `$080000` en comptant sur le miroir actuel (certains tests `saturn_sound_cpu` supposent le miroir) ; ne pas changer sans oracle matériel.

**68000-01b — Exception 3 (address error) jamais produite, aucun contrôle d'adresse impaire**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_m68k_cpu.h:38-42,55-59,79-92` : `m68k_direct_rd16` lit `p[0]<<8|p[1]` sans tester `a & 1` ; `m68k_rd16`/`m68k_wr16`/`m68k_rd32`/`m68k_wr32` ne contrôlent pas la parité ; `sat68k_bus_read` `saturn_m68k.c:40-51` lit les octets un par un. Aucun `m68k_exception(m, 3, ...)`.
- **PREUVE DOC** : ST-077-R2 p. 7 Table 1.2 : vecteur 3 `00000CH` « Address error » ; M68000PRM Table B-1 p. B-2 : vecteur 3 `00C` « Address Error », Figure B-2 p. B-3 « MC68000 Bus or Address Error Exception Stack Frame » (mots R/W, I/N, fonction, adresse, IR, SR, PC). Le 68000 lève une address error pour un accès mot/long à une adresse impaire (cf. M68000PRM p. 4-131, exemple MOVEP « Word transfer to/from (odd address) »).
- **IMPACT** : faible. Les compilateurs/assembleurs 68000 alignent les mots/longs ; seuls un code volontairement bancal ou un bug de driver déclencherait l’exception sur console, et le comportement actuel (lecture décalée silencieuse) est différent mais hors logiciel conforme.
- **CORRECTION** : dans `saturn_m68k_cpu.h` (ou `m68k_ops.h`), avant tout accès 16/32 bits, tester `(a & 1u)` en mode données (pas pour fetch/instruction) et appeler `m68k_exception(m, 3, pc)` après empilement de la trame 14 octets (ou format 0 simplifié selon oracle) ; attention aux accès octets autorisés et aux `MOVE.W` vers A7 post-incrément (A7 pair). Effort M (≈40 lignes + éventuel émetteur compilé). Test : `MOVE.W $1001,D0` → vecteur 3, SR/PC/adresse empilés ; `MOVE.B $1001,D0` reste normal.
- **RISQUE** : moyen ; si des pilotes existants font des accès impairs involontaires mais « fonctionnent » sur l’émulateur, ils planteront comme sur console ; TAS si un jeu a un accès impair non détecté aujourd’hui (peu probable).

**68000-01c — Exception 8 (privilege violation) jamais produite : instructions privilégiées exécutées en mode utilisateur**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `m68k_interp.h:223-256` : `case 0x4e70` (RESET), `0x4e72` (STOP), `0x4e73` (RTE), `0x4e60..` (MOVE USP), `0x46c0`/`0x46c0` (MOVE to SR, `l.325`) et `m68k_set_sr` (`m68k_ops.h:228-234`) ne testent jamais `m->sr & M68K_S` ; `m68k_exception` n’est jamais appelé avec le vecteur 8. `m68k_set_sr` se contente de permuter A7/USP si S change (`m68k_ops.h:229`).
- **PREUVE DOC** : M68000PRM §1.3 p. 1-8 : « System programmers use the supervisor programming model to […]» ; Table 3-10 p. 3-13 liste `MOVE to SR`, `MOVE USP`, `RESET`, `RTE`, `STOP` comme « Privileged » ; p. 6-83 (RESET) : « Operation: If Supervisor State Then Assert RESET … Else TRAP » ; Table B-1 p. B-2 vecteur 8 `020` « Privilege Violation ». ST-077-R2 p. 7 Table 1.2 : vecteur 8 « Privilege violation ».
- **IMPACT** : faible. Le driver son du BIOS tourne normalement en superviseur (SR `$2700` au reset, `m68k_interp.h` n’abaisse jamais S sauf MOVE to SR) ; un jeu en mode utilisateur qui exécuterait `MOVE to SR` ou `STOP` sur console prendrait une exception, ici il agit silencieusement (écart de correction, mais logiciel hors spec).
- **CORRECTION** : dans `m68k_interp.h` (et l’émetteur `recompiler/src/cpu/m68k/emitter.cpp` pour le code compilé) : pour `MOVE to SR`/`ORI/ANDI/EORI to SR`, `STOP`, `RESET`, `RTE`, `MOVE USP`, tester S avant exécution et appeler `m68k_exception(m, 8, pc)` ; prévoir que l’exception ne se déclenche pas sur les opérations CCR. Effort M-L (≈80 lignes interpréteur + émetteur). Test : en mode utilisateur (SR S=0), `MOVE #$2700,SR` → vecteur 8, SR et PC empilés ; en superviseur, comportement normal.
- **RISQUE** : moyen-élevé ; tout pilote qui tourne par erreur en mode utilisateur et utilise une instruction privilégiée passera de « fonctionne » à « exception » (comme sur console) ; TAS si un jeu such code existe.

**68000-01d — Exception 9 (trace) jamais produite malgré le bit T conservé**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `m68k_ops.h:228-234` `m68k_set_sr` conserve le bit 15 (`v &= 0xa71fu;` inclut `0x8000`) ; aucune occurrence de trace dans `m68k_interp.h`/`m68k_ops.h` (recherche `M68K_T`, `trace`, `0x8000u` : seul le masque de SR, pas de test après instruction). Aucun `m68k_exception(..., 9, ...)`.
- **PREUVE DOC** : M68000PRM §1.3.2 p. 1-10, Figure 1-8 : « T1 T0 = 1 0 : TRACE ON ANY INSTRUCTION » ; Table B-1 p. B-2 : vecteur 9 `024` « Trace » ; p. 3-21 : « NOP is considered a change of flow instruction and traps for trace on change of flow » ; ST-077-R2 p. 7 Table 1.2 : vecteur 9 « Trace ».
- **IMPACT** : faible. Aucun jeu commercial ne laisse T=1 en production ; seuls des moniteurs/débuggeurs ou des code de test dépendent de la trace.
- **CORRECTION** : ajouter en fin d’exécution d’instruction (interpréteur et émetteur) le test du bit T, avec trame d’exception 4 mots (ou format 0) et vecteur 9 → `VBR+0x24` (VBR=0 ici) ; gérer T0/T1 = 1/0 (toute instruction) et 0/1 (changement de flux) si M68000 le permet (le 68000 n’a qu’un bit T, mode « toute instruction »). Effort M-L. Test : mettre bit T, exécuter NOP, vérifier IRQ vecteur 9 et pile.
- **RISQUE** : faible (aucun logiciel valide ne met T) ; TAS si un jeu utilise T pour un anti-debug (très rare).

**68000-01e — Préchargement d'instructions non modélisé**  
- **VERDICT : SANS OBJET** (la doc fournie ne donne pas de modèle de préchargement exploitable ; choix d’implémentation)
- **PREUVE CODE** : `m68k_interp.h:106-117` charge le temps de table, `m68k_step_interp` lit l’opcode (`m68k_rd16(pc)`), `l.262-266` commentaire sur le surcoût de branchement ; `m68k_cpu.h` n’a pas d’état de file de préchargement. ST-065 (SSBug) p. 41/44 mentionne le « command prefetch » pour la désassemblage, pas un comportement matériel à reproduire.
- **PREUVE DOC** : ST-065-R1 p. 41 et 44 : « Due to the MC68000 command prefetch, disassembly … » / « there is a command prefetch that was not executed at … » (outil de debug). M68000PRM ne traite pas le préchargement dans les temps d’instruction fournis au dossier ; aucun manuel Sega du dossier n’en fait une exigence de fidélité.
- **IMPACT** : faible (quelques cycles sur les branchements et accès auto-modifiants), pas de différence fonctionnelle.
- **CORRECTION** : aucune ; sinon documenter la limite et tester les cas de branchement (déjà couverts par `saturn_sound`). Effort S (test/doc).
- **RISQUE** : nul.

**68000-02a — Table des temps d'instruction « non vérifiable exhaustivement », source MC68000 User's Manual absente**  
- **VERDICT : INCERTAIN** (non vérifiable dans le dossier)
- **PREUVE CODE** : `targets/m68k/runtime/m68k_time.h:1-9` : « 68000 instruction times, from the MC68000 user's manual (section 8) » ; table `m68k_cycles` `l.109-218` ; `m68k_ea` `l.17-31` ; surcoûts `m68k_branch_taken`, `m68k_dbcc`, `m68k_scc`, `m68k_mulu_cycles`/`muls` `l.221-233`, `m68k_divu_cycles`/`divs` `l.237-263` ; tests épinglés `memscan/tests/test_saturn_m68k_timing.c:19-33`.
- **PREUVE DOC** : le dossier ne contient que `M68000PRM.txt` (*M68000 Family Programmer's Reference Manual*), qui ne contient pas les tableaux de temps d’instruction (recherche `execution time`, `timing`, `clock cycles` : aucun résultat ; seules les descriptions d’instructions et l’annexe B des vecteurs). ST-077-R2 p. 10 ne donne que la fréquence « MC68EC000-12 (Operating frequency 11.2896MHz) ». Le manuel cité (MC68000 User's Manual §8) est absent.
- **IMPACT** : moyen si des cycles sont faux (tempo, timers, boucles serrées) ; les valeurs épinglées par test (NOP 4, MOVEQ 4, MOVE.W 4, ADD.W 4, ADDI.W 8, BRA 10, BSR.W 18, RTS 16, JSR (A0) 16, TRAP 34, LINK 16, MULU 38, MOVE.W abs.W 12, JSR abs.l 20) sont celles des tables Motorola usuelles, mais le reste (~65 000 opcodes) n’est pas confronté à une source du dossier.
- **CORRECTION** : ajouter le MC68000 User's Manual (ou ses tables) au dossier de référence, puis écrire un test exhaustif généré contre ces tables (pas seulement 14 valeurs) ; documenter les cas Saturnus (68000-02b). Effort M (collecte/validation). Dépendance : manuel absent.
- **RISQUE** : corriger la table modifierait le temps de toutes les instructions, l’audio/TAS et les échéances timers ; à faire uniquement avec comparaison oracle/films.

**68000-02b — Corrections Saturnus explicites (JSR (d16,PC)/RTS) hors manuel**  
- **VERDICT : INCERTAIN** (écart volontaire pour la synchronisation, sans preuve documentaire dans le dossier)
- **PREUVE CODE** : `m68k_interp.h:261-262` : `else if (!(op & 0x0040u)) m68k_spend(m, M68K_READ_WAIT(m) ? (unsigned)-2 : 0u); // JSR with an extension word: Saturnus 20 cycles for (d16,PC)` ; `l.233` `case 0x4e75: ... m68k_spend(m, M68K_READ_WAIT(m) ? (unsigned)-4 : 0u);` pour RTS ; `m68k_interp.h:16-18` macro `M68K_ADJUST`.
- **PREUVE DOC** : M68000PRM ne contient pas ces temps (voir 68000-02a) ; ST-077 ne les donne pas. Le commentaire cite Saturnus, pas un manuel.
- **IMPACT** : affecte la synchronisation fine des sous-routines du driver son ; sans doc, impossible de trancher contre le matériel.
- **CORRECTION** : conserver tel quel pour TAS ; documenter dans `SH2.md`/doc Saturn que ces deux ajustements sont des mesures Saturnus ; test : `test_saturn_m68k_timing` avec accès bus Saturn (le test actuel appelle `m68k_cycles` sans attendre de bus, donc il ne vérifie pas les `-2/-4` appliqués dans `m68k_interp.h`).
- **RISQUE** : élevé si on retire ces corrections (désync TAS) ; ne pas toucher.

**68000-03 — Boucles d'attente 68000 avancées par laps entiers (non vérifiable au regard de la doc)**  
- **VERDICT : SANS OBJET** (optimisation interne documentée nulle part dans les manuels Sega ; présente pour la vitesse)
- **PREUVE CODE** : `targets/m68k/runtime/m68k_wait.h:27-128` : `m68k_wait_decode` n’accepte que `TST/BTST #n/CMPI` et `ADDQ/CLR` sur `ea==0x38/0x39` (adresses absolues, `l.63-64`), refuse toute écriture qui recouvre un test ou une autre écriture (`l.48-52`), refuse les tailles >1 impaires (`l.72`) et les accès hors RAM (`l.73-74`) ; `m68k_wait_step` avance `laps = horizon/period - 2` et applique `ADDQ` (`l.107-120`). Appel `saturn_m68k.c:211-217`.
- **PREUVE DOC** : aucun manuel Sega du dossier ne décrit cette optimisation ; seule contrainte matérielle : le 68EC000 est cadencé à 11,2896 MHz (ST-077 p. 10).
- **IMPACT** : nul fonctionnellement sur les boucles reconnues ; accélération importante de l’émulation. Risque théorique : un faux positif reconnaissant une boucle dont une écriture influence un test (le décodeur l’interdit par recouvrement) ou un porteur externe (interruption uniquement entre instructions/slices, donc l’écriture ADDQ/CLR n’est jamais faite par un autre maître pendant le saut).
- **CORRECTION** : aucune ; ajouter un test ciblé de faux positifs (écriture recouvrant un test, branchement au milieu, écriture par DMA/CD) et vérifier que `wait_skipped` reste 0 sur ces cas. Effort S (test).
- **RISQUE** : faible ; si le modèle de tranches/interruptions change, l’horizon de saut doit rester borné pour ne pas avancer une écriture avant une IRQ.

### 9.2 Bus, mémoire et horloge du 68000

**68000-04a — `$080000-$0FFFFF` aliasé sur la RAM son au lieu de la zone interdite**  
- **VERDICT : CONFIRMÉ** (avec nuance : Figure 4.58 p. 89 du même manuel montre une « 4Mbit (2nd) » à `$080000` dans la configuration MEM4MB=1, ce qui explique la contradiction interne de ST-077 et le test actuel)
- **PREUVE CODE** : `saturn_m68k.c:29-35,50` : `const unsigned off = x24 & 0x7ffffu; if (x24 < 0x100000u && off <= 0x80000u - size ...) { const uint8_t *p = s->state.sound + off; ... }` et `x < 0x100000u ? s->state.sound[x & 0x7ffffu] : ...` ; écriture `l.66` `s->state.sound[x & 0x7ffffu] = b;` ; `m68k_wait.h` accepte aussi le second miroir (`wait_ram` `saturn_m68k.c:119`). Le test `m0boy/tests/saturn_sound_cpu_test.c:31-46` exécute le code dans le second miroir (`pc += 0x80000`).
- **PREUVE DOC** : ST-077-R2 p. 4, Figure 1.3 : `000000H-07FFFFH` « Sound Memory (RAM) Usable Capacity: 4Mbit » ; `080000H-0FFFFFH` « Sound Memory Expansion Area — Not installed. Access is Forbidden » ; p. 2 : « It has a capacity of 4Mbit (512KByte) ». Nuance : p. 89 Figure 4.58 montre pour MEM4MB=1 deux blocs « 4Mbit (1st) 000000-07FFFF » et « 4Mbit (2nd) 080000-0FFFFF », mais le Table 4.32 indique « Uses 4Mbit DRAM » et Saturn n’a que 4 Mbit (p. 2, p. 5 : mise à 1 avant téléchargement) ; la seconde zone est l’extension non installée de la Figure 1.3. « Access is Forbidden » ne précise pas la valeur lue (0, FF, bus error).
- **IMPACT** : faible/nul pour les jeux valides qui restent dans `$000000-$07FFFF`. Un accès erroné à `$080000-$0FFFFF` lit/écrit la RAM au lieu d’être ignoré/erreur ; le test actuel impose ce miroir.
- **CORRECTION** : si l’on veut suivre Figure 1.3, faire renvoyer 0/FF ou lever une bus error (voir 68000-01a) pour `$080000-$0FFFFF` ; effort S (condition `x < 0x80000` au lieu de `x < 0x100000` dans `sat68k_bus_read/write`, `wait_ram`, et adapter le test `saturn_sound_cpu` qui utilise le second miroir comme référence interpréteur). Dépendance : comportement réel de la zone non documenté (l’oracle Saturnus/BizHawk peut laisser le miroir).
- **RISQUE** : moyen ; des jeux/pilotes ou des tests s’appuient peut-être sur l’alias (le test doit être réécrit avec un autre espace de référence) ; TAS si un jeu utilise involontairement `$080000+`.

**68000-04b — Fenêtre de registres SCSP élargie à `$100000-$100FFF` au lieu de `$100000-$100EE3`**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_m68k.c:50` : `x < 0x101000u ? s->state.scsp[x & 0xfffu] : 0` (lecture) ; `l.67` `else if (x < 0x101000u)` (écriture dans `scsp[x & 0xfffu]` sans vérifier `<= 0xEE3`). `saturn.h:203` : `scsp[0x1000]`.
- **PREUVE DOC** : ST-077-R2 p. 4 Figure 1.3 : « Control Register Area `100000H`–`100EE3H` » ; p. 31 Figure 4.5 : « DSP Control Register 100700H … 100EE3H » ; p. 24 Figure 4.1 : carte des registres `100000H-100EE3H`. Au-delà de `100EE3H`, aucune fonction n’est définie (et `100EE4H` est cité p. 101 comme « empty memory » utilisée par le DMA, pas comme registre ordinaire).
- **IMPACT** : nul/faible. Les jeux valides n’accèdent pas au-delà de `$100EE3` ; un accès erroné écrit/relit un octet au lieu d’être ignoré.
- **CORRECTION** : `saturn_m68k.c:50,67` : limiter à `0x100EE4u` (ou masquer/retourner 0 au-delà) ; effort S. Test : écrire à `$100EE4` et `$100FFF`, vérifier que la lecture renvoie 0 et que l’écriture n’est pas conservée.
- **RISQUE** : faible ; si un driver utilise par erreur `$100EE4-$100FFF` comme scratch, il perdra ces octets (comme sur matériel si non documenté).

**68000-04c — Accès mot/long au dernier octet de la RAM qui « boucle » sur `$000000`**  
- **VERDICT : SANS OBJET** (comportement non spécifié par ST-077 ; le code documente le repli par le bus)
- **PREUVE CODE** : `saturn_m68k_cpu.h:38-48,55-65` : les accès directs sont refusés si `a >= 0x7FFFF` (ou `a+2 >=`), puis `m68k_rd16`/`rd32` passent par `sat68k_bus_read` ; `saturn_m68k.c:50` lit `sound[(a+i) & 0x7ffff]`, d’où `$7FFFF+1 → $00000`.
- **PREUVE DOC** : ST-077-R2 p. 4 Figure 1.3 ne définit pas le comportement d’un accès à cheval sur `$7FFFF/$080000` (zone d’extension interdite). Aucune phrase du manuel sur le rebouclage.
- **IMPACT** : nul pour un logiciel valide (accès au-delà de `$7FFFF` déjà hors RAM). 
- **CORRECTION** : aucune ; si l’on retire le miroir (68000-04a), un accès à cheval doit probablement lire 0/FF pour la partie hors RAM plutôt que reboucler ; à décider avec l’oracle. Test : lecture mot à `$7FFFF`.
- **RISQUE** : nul si `$080000-$0FFFFF` reste aliasé ; léger si on sépare les deux.

**68000-05a — Modèle de bus 6 cycles lecture / 4 écriture issu de Saturnus**  
- **VERDICT : SANS OBJET** (choix de modèle de bus faute de doc Saturn détaillée)
- **PREUVE CODE** : `saturn_m68k_cpu.h:16-17` « Sound RAM: 6-cycle reads, 4-cycle writes (Saturnus SoundCPU_BusRead/ReadInstr) » `#define M68K_READ_WAIT(m) 2u` ; `l.68-72` `sat68k_wait` ajoute 2 cycles par lecture ; les écritures n’ajoutent rien (`l.85-92,100-104`).
- **PREUVE DOC** : ST-077-R2 p. 10 donne seulement « MC68EC000-12 … Operating frequency 11.2896MHz » ; aucun tableau de temps de bus du 68EC000 dans ST-077. 13-APR-94 p. 7 : « Because the 68EC000 shares RAM on a time-sharing basis with […]» ST-097/ST-077 §3.2 décrivent la priorité mémoire (PCM/DSP > refresh > DMA > main CPU > sound CPU) mais pas les temps par cycle du 68K.
- **IMPACT** : moyen si le nombre de cycles par accès diffère du matériel (timing du driver, timers). Les valeurs 6/4 sont cohérentes avec un 68000 à 4 cycles de bus de base + 2 attentes Saturnus ; sans doc, non vérifiable.
- **CORRECTION** : documenter la source (Saturnus) et garder comme profil par défaut ; éventuellement ajouter une option de modèle « matériel documenté » une fois des mesures disponibles. Effort S (doc). Test : compter cycles d’un `MOVE.W (A0),D0` avec/sans attentes (`saturn_sound_cpu`).
- **RISQUE** : élevé si on modifie les attentes (TAS/sync du driver son).

**68000-05b — Contention RAM 68EC000/SCSP (demi-vitesse à charge SCSP) non modélisée**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_m68k_cpu.h:17` attente fixe `2` pour toute lecture, sur RAM comme sur registres ; aucun compteur d’activité SCSP/voix/DSP dans `sat68k_wait` ni dans `saturn_snd_tick` (`saturn_m68k.c:380-433`). `saturn_m68k.c:60` ne rattrape que les samples dus, pas la priorité mémoire.
- **PREUVE DOC** : 13-APR-94 p. 7 : « Because the 68EC000 shares RAM on a time-sharing basis with […]» ST-077-R2 p. 20-21 §3.2 « Memory Access Control » : 128 cycles mémoire par échantillon (22,68 µs), 2 cycles refresh → 126 utilisables ; « The sound generator uses two memory cycles to produce sound […]» ; « When EG at maximum attenuation 3FFH, does not access memory » ; priorité : PCM/DSP > refresh > DMA > main CPU > sound CPU ; « The sound CPU operating speed will decrease when using the SCSP built-in DMA » ; §3.1 p. 18 : « the main CPU has higher priority than the sound CPU, so the […]».
- **IMPACT** : faible à moyen. Lorsque le SCSP lit 32 slots + DSP + DMA, le 68000 réel attend des créneaux RAM et ralentit (jusqu’à ~moitié) ; le modèle le fait tourner à vitesse fixe, donc les timers/boucles du driver son peuvent avancer par rapport à la charge audio. Les jeux calés sur VBlank/commande son ne voient souvent rien ; les musiques très chargées ou les timings fins peuvent dériver.
- **CORRECTION** : implémenter dans `saturn_m68k.c` un budget de cycles RAM par échantillon (126 cycles, consommation 2×nombre de slots actifs non muets + accès DSP + DMA + refresh), en retardant `run_core`/les accès RAM du 68K quand le budget est épuisé ; effort L (orchestration avec `saturn_scsp_sound_render` et le DMA SCSP). Dépendance : modèle exact des accès DSP par pas (ST-077 p. 21 « DSP accesses memory a maximum of 64 times »). Test : 32 slots actifs vs muets, mesurer les cycles du 68K par échantillon ; vérifier la demi-vitesse max.
- **RISQUE** : élevé sur l’audio/TAS : ralentir le 68K change les échéances de tous les drivers ; les films TAS Saturnus (qui ne modélisent probablement pas cette contention) divergeraient. À réserver à un profil de fidélité matérielle.

**68000-05c — Temps d'accès aux registres SCSP depuis le 68K non modélisés**  
- **VERDICT : INCERTAIN**
- **PREUVE CODE** : `saturn_m68k_cpu.h:73-103` : `m68k_rd8/16/32` appliquent le même `M68K_READ_WAIT` de 2 cycles que l’adresse soit dans `sound[]` ou dans `$100000+` ; les écritures n’ajoutent aucun cycle ; `sat68k_bus_write` (`saturn_m68k.c:56-96`) ne facture pas de wait spécifique.
- **PREUVE DOC** : ST-077-R2 p. 18 §3.1 décrit le wait `MCRDYN` de l’interface **main CPU** (SCU) : « When there is a request to read or write, the SCSP buffer g […]» ; aucune phrase équivalente pour l’interface du **sound CPU** (§3.1 « Sound CPU Interface » ne donne que le câblage, p. 18). ST-077 p. 21 indique seulement que le DMA SCSP ralentit le sound CPU.
- **IMPACT** : faible/indéterminé ; les accès aux registres SCSP par le 68K sont moins fréquents que les accès RAM ; sans doc, impossible de dire si l’attente existe et combien de cycles.
- **CORRECTION** : aucune tant que la mesure manque ; ajouter un test de cycles d’accès registre vs RAM (`saturn_sound_cpu`) et une référence oracle. Effort S.
- **RISQUE** : modification des attentes registres = risque TAS/audio.

**68000-06a-1 — « La SCSP n'est pas réinitialisée (registres à zéro, ~30 µs) par SNDON/SNDOFF »**  
- **VERDICT : RÉFUTÉ** (SNDON/SNDOFF ne réinitialisent que le CPU son ; la doc ne leur attribue pas le reset SCSP)
- **PREUVE CODE** : `saturn_m68k.c:223-235` : `void saturn_snd_command(Saturn *s, int on) { ... if (!on) { s->state.snd.on = 0; return; } ... core.stopped = 0; core.sr = 0x2700; core.usp = 0; core.a[7] = m68k_rd32(&core, 0); core.pc = m68k_rd32(&core, 4); ... s->state.snd.on = 1; s->state.snd.budget = 0; }` : ne touche ni `state.scsp` ni `state.sound` ni les voix ; c’est cohérent avec SNDOFF qui préserve la mémoire son.
- **PREUVE DOC** : ST-169-R1 p. 25 (SNDON) : « Function: Turns on the sound CPU (MC68EC000). » ; p. 26 (SNDOFF) : « Function: Turns off the sound CPU (MC68EC000). » ; Remarks : « Even if the sound CPU is turned off using this command, the […]» ST-077-R2 p. 5 décrit le reset de la SCSP **à la mise sous tension par le SMPC** (« After the sound system power is turned on, it is reset by t […]»), pas à chaque SNDON. ST-081-R5 p. 37 (Starting the Sound System) demande d’initialiser les registres SCSP puis d’« annuler le reset du sound CPU » — pas de reset SCSP par SNDON.
- **IMPACT** : nul ; le comportement du code (conserver registres/slots/RAM entre SNDOFF/SNDON) est celui attendu quand le CPU est simplement arrêté/relancé pour charger un driver.
- **CORRECTION** : aucune ; si l’on veut le reset de mise sous tension SCSP, l’appliquer dans `saturn_reset` (déjà `memset` state pour le reset matériel) et non dans SNDON/SNDOFF. Test : SNDOFF/SNDON conserve une voix/registre SCSP ; reset global les remet à 0.
- **RISQUE** : nul.

**68000-06a-2 — Durée de SNDON/SNDOFF : 92 horloges SMPC (~23 µs) au lieu du minimum 30 µs**  
- **VERDICT : CONFIRMÉ** (mais le « 30 µs » invoqué par l’audit n’est pas l’attente d’init SCSP ; c’est le temps d’exécution minimal ST-169)
- **PREUVE CODE** : `saturn_devices.c:1157-1159` : `const unsigned delay = command == 0x19u || command == 0x1au || command == 0x06u || command == 0x07u ? smpc_cycles(s, 92) : 300u; s->state.smpc_done = s->state.cycles + delay;` ; `smpc_cycles` `l.1076-1079` : `(clocks * second_cycles + 3999999) / 4000000` (SMPC 4 MHz). 92/4 MHz = 23 µs.
- **PREUVE DOC** : ST-169-R1 p. 25 et p. 26, tableau d’en-tête des commandes SNDON/SNDOFF : « Execution Time max XXX min 30 µsec ». ST-077-R2 p. 5 : « The SCSP will initialize the internal registers, etc. for a […]» (reset d’alimentation).
- **IMPACT** : faible. Un programme qui attend la fin de commande (SF/OREG31) voit SNDON/SNDOFF terminer ~7 µs plus tôt qu’une console ; les jeux synchronisés sur VBlank ne le voient pas.
- **CORRECTION** : `saturn_devices.c:1158` : porter le délai SNDON/SNDOFF à au moins 120 horloges SMPC (30 µs) si l’on suit ST-169 ; garder 92 pour RESENAB/RESDISA (ou vérifier ST-169 p. 32 qui donne 30 µs pour RESENAB/RESDISA aussi). Effort S. Dépendance : ST-169 p. 25-26, p. 32-33 (temps des commandes de type B). Test : `saturn_pad`/SMPC mesurer `smpc_done - cycles` pour `$06/$07` ≥ 30 µs.
- **RISQUE** : faible/moyen sur TAS si un film dépend du moment exact de reprise du 68000 (SNDON) ; Saturnus utilise 92 horloges, donc changement de référence.

**68000-06a-3 — D0-D7/A0-A6 non remis à zéro par SNDON**  
- **VERDICT : SANS OBJET** (non spécifié par le 68000 ; l’audit le reconnaît « acceptable »)
- **PREUVE CODE** : `saturn_m68k.c:228-233` ne modifie que `core.stopped`, `core.sr`, `core.usp`, `core.a[7]`, `core.pc` ; `core.d`/`core.a[0..6]` viennent de `load_core(s)` (`l.229`, copie de `state.snd.d/a`).
- **PREUVE DOC** : M68000PRM §? reset exception: le manuel décrit les vecteurs de reset et le chargement SSP/PC, SR=`$2700`, mais les registres de données/adresses autres que SSP ne sont pas définis par le reset (recherche « reset » dans M68000PRM : vecteurs, instruction RESET, pas de valeurs initiales D/A). ST-077-R2 p. 5 : « the sound CPU reads the reset vector and jumps to the PC value ».
- **IMPACT** : nul (les drivers initialisent leurs registres).
- **CORRECTION** : aucune.
- **RISQUE** : nul.

**68000-07a — `TAS` accepté et exécuté malgré la restriction ST-TECH-51**  
- **VERDICT : CONFIRMÉ** (écart à la restriction ; le comportement matériel exact n’est pas spécifié)
- **PREUVE CODE** : `m68k_time.h:102` `m68k_legal` accepte `case 5: size==3 ...` / TAS via `case 4: ... case 10: return ea & DATA_ALT;` (`l.75` regroupe TST/TAS) ; `m68k_interp.h:331-336` exécute TAS : `m68k_logic(m, v, 1); m68k_operand_write(m, dst, v | 0x80u, 1);` ; aucun rejet dans `sat68k` (ST-TECH-51 n’est pas référencé dans le runtime).
- **PREUVE DOC** : ST-TECH-51 restriction 1 : « The following instructions codes cannot be used in programs […]» ; ST-065-R1 p. 45 : « The TAS command cannot be used with the Saturn and developm […]»
- **IMPACT** : nul pour les jeux conformes (la restriction est une règle développeur ; aucun driver Sega valide n’utilise TAS) ; un driver non conforme fonctionnerait ici au lieu de rencontrer l’incompatibilité console.
- **CORRECTION** : soit laisser tel quel (plus permissif), soit ajouter un mode strict qui traite TAS comme instruction non supportée (illégale/exception 4 ou arrêt) ; le manuel ne dit pas quel comportement exact (« incompatibility error may occur »), donc aucune correction fidèle certaine. Effort S (option) ; test `m68k_illegal` à conserver pour le comportement standard.
- **RISQUE** : si on rejette TAS par défaut, des pilotes non conformes qui passaient cassent ; TAS possible si un jeu utilisait TAS hors spec.

**68000-07b — `RESET` : restriction acceptée, et « NOP de 4 cycles » (erreur de l'audit)**  
- **VERDICT : CONFIRMÉ** (acceptation de RESET malgré la restriction ST-TECH-51 ; le coût réel est de 132 cycles, pas 4 — voir 68000-07c)
- **PREUVE CODE** : `m68k_interp.h:223` `case 0x4e70: return; /* RESET: devices only */` (aucun périphérique n’est réinitialisé) ; `m68k_time.h:152` `case 0x4e70: return 132; /* RESET */` ; `m68k_interp.h:114` facture `m68k_spend(m, M68K_ADJUST(m, op, time))` donc **132 cycles** (pas 4).
- **PREUVE DOC** : ST-TECH-51 restriction 1 : RESET ne doit pas être utilisé ; ST-065-R1 p. 45 : « external devices cannot be reset with the RESET command » ; M68000PRM p. 6-83 : « Description: Asserts the RSTO signal for 512 (124 for MC680 […]» — le coût de 132 cycles du manuel est donc plausible pour un 68000 standard, mais l’instruction est interdite sur Saturn.
- **IMPACT** : nul pour les jeux conformes ; un driver qui utilise RESET ne réinitialise rien (comme une console où l’instruction est non supportée/inopérante) et consomme 132 cycles (coût standard du manuel, pas 4).
- **CORRECTION** : conserver le coût 132 si l’on accepte l’instruction ; corriger la description de l’audit. Si mode strict ST-TECH-51, traiter RESET comme non supporté (même choix que TAS). Effort S. Test : `MOVE` encadrant `RESET`, mesurer 132 cycles et vérifier qu’aucun périphérique n’est touché.
- **RISQUE** : faible ; changer le coût à 4 cycles accélérerait le 68000 et casserait la synchronisation sans raison.

**68000-07c — « RESET est un NOP de 4 cycles » (erreur de l'audit)**  
- **VERDICT : RÉFUTÉ**
- **PREUVE CODE** : `m0boy/targets/m68k/runtime/m68k_time.h:150-153` : `case 0x4e70: return 132; /* RESET */` ; `m68k_interp.h:108-116` : `const unsigned time = ... m68k_times[op]; ... m68k_spend(m, M68K_ADJUST(m, op, time));` puis `case 0x4e70: return; /* RESET: devices only */` (`l.223`). Le coût facturé est donc 132 cycles, pas 4.
- **PREUVE DOC** : M68000PRM p. 6-83 (RESET) : « Asserts the RSTO signal for 512 (124 for MC68000, MC68EC000 […]» — un coût de 132 cycles est cohérent avec le manuel MC68000 (table de temps standard), et surtout le code ne facture pas 4. ST-TECH-51 interdit seulement l’instruction.
- **IMPACT** : nul (l’audit se trompait de coût) ; un driver utilisant RESET aurait 132 cycles et aucun reset périphérique.
- **CORRECTION** : aucune (conserver 132) ; corriger la phrase de l’audit. Test : `m68k_illegal`/un test de cycles mesure 132 pour opcode `$4E70` (hors attentes bus).
- **RISQUE** : nul.

### 9.3 Interruptions, STOP, SNDON/SNDOFF

**68000-08a — Niveau d'interruption 7 traité comme un niveau ordinaire (non pris quand le masque SR vaut 7)**  
- **VERDICT : INCERTAIN** (le code fait bien `level > masque`, mais la preuve documentaire « niveau 7 non masquable » n’est pas dans les manuels fournis)
- **PREUVE CODE** : `m68k.c:202-208` : `const unsigned level = irq_level(s); if (level > ((m->sr >> 8) & 7u)) { m68k_interrupt(m, level); ... }` ; `m68k_ops.h:251-259` : `m68k_set_sr(... & 0xf8ffu | (level << 8))` ; `STOP` `m68k_interp.h:225` puis réveil `m68k_ops.h:259` `m->stopped = 0;` uniquement quand `m68k_interrupt` est appelée, donc si aucun niveau > masque ne survient, STOP ne sort pas.
- **PREUVE DOC** : ST-077-R2 p. 7, Table 1.2 : niveau 7 « Auto vector level 7 interrupt » avec la note : « The sound development tools supplied by this company use th […]» ; ST-077 p. 98-100 : niveau 0 = pas d’interruption, valeurs 1-7 ; M68000PRM p. 1-10 : « I2, I1, and I0 define the interrupt mask level » sans phrase sur un niveau 7 non masquable (recherche `nonmaskable`, `non-maskable`, `level 7` : seul le vecteur 31 figure dans Table B-1 p. B-2). L’audit cite « M68000PRM §1-3 (… niveau 7 non masquable) » : cette affirmation n’est **pas** dans le `M68000PRM.txt` fourni.
- **IMPACT** : faible si le matériel 68000 réel n’a pas de NMI niveau 7 (à confirmer) ; si le niveau 7 est réellement non masquable sur MC68000, un driver qui l’utilise avec masque 7 (ou STOP avec masque 7) resterait bloqué. ST-077 réserve le niveau 7 aux outils Sega, donc peu de jeux concernés.
- **CORRECTION** : vérifier sur le manuel MC68000 User's Manual / oracle si le niveau 7 ignore le masque ; si oui, modifier `run_core` (`level == 7 || level > masque`) et le réveil STOP ; effort S. Test : niveau 7 avec SR masque 7 → vecteur 31 ; niveau 7 réveille STOP.
- **RISQUE** : moyen ; changer l’acceptation du niveau 7 peut déclencher le NMI pendant des sections masquées (TAS/timings).

**68000-08b — Interruptions : vecteur automatique, prise entre instructions, 44 cycles, empilement PC/SR, masque, STOP**  
- **VERDICT : CONFIRMÉ (conforme) sauf réserve 68000-08a** (pas de nouveau défaut)
- **PREUVE CODE** : `saturn_m68k.c:202-208` ; `m68k_ops.h:251-259` : `m68k_spend(m, 44); ... m68k_push32(m, m->pc); m68k_push16(m, old); m->pc = m68k_rd32(m, (24u+level)*4u); m68k_spend(m, 3u*M68K_READ_WAIT(m)); m->stopped = 0;` ; `m68k_set_sr` conserve les bits bas et force S (`m68k_ops.h:228-234`). Le test `m68k_runtime` vérifie niveau 3 : PC, masque, 44 cycles (hors attentes Saturn).
- **PREUVE DOC** : ST-077-R2 p. 7 Table 1.2 : vecteurs 24-30 « Auto vector level 1-7 interrupt » ; p. 95-100 §4.4 : registres et niveaux ; M68000PRM Table B-1 p. B-2 : vecteurs 25-31 « Level 1-7 Interrupt Autovector » ; §1.3.2 p. 1-10 : bits I2-I0 du SR.
- **IMPACT** : conforme ; pas de défaut supplémentaire (l’attente de 3×2 cycles ajoutée sur Saturn est cohérente avec le bus matériel).
- **CORRECTION** : aucune.
- **RISQUE** : nul.

---

## Section 10 — BIOS émulé (HLE)

### 10.1 Architecture, profils et zone de travail

**HLE-01a — Contenu de la zone de travail/tables « divergent » : observations US 1.00a codées en dur**  
- **VERDICT : SANS OBJET** (choix clean-room du HLE ; les manuels ne définissent pas les octets internes de la ROM BIOS ni ces valeurs)
- **PREUVE CODE** : `saturn_hle_mem.c:195-214` : `put32(s, HLE_WORK_BASE + 0x240u, 0x32524459u); /* "2RDY" */ put32(s, HLE_WORK_BASE + 0x248u, 0x00002000u); put32(s, HLE_WORK_BASE + 0x260u, 0x06000d00u); put32(s, HLE_WORK_BASE + 0x290u, 0);` ; `saturn_hle_boot.c:20` écrit `$290 = 3` après lecture de l’en-tête disque (`seed_header_fields`) ; commentaire `saturn_hle_mem.c:6-9` : « observations of the hand-off surface … not BIOS code or tables copied from an image. »
- **PREUVE DOC** : ST-162-R1 p. 1-2 (*System Program*) décrit uniquement la disposition : « the master SH2 interrupt vector table is at the beginning o […]» et les vecteurs/priorités ; ST-079B-R3 p. 3-4 décrit le rôle de la Boot ROM sans donner le contenu de sa zone de travail ni ces valeurs. Aucune valeur `"2RDY"`, `$2000` ou `$290=3` n’est documentée.
- **IMPACT** : faible. Les jeux qui appellent les services publiés (table de pointeurs) fonctionnent ; ceux qui lisent des données BIOS internes non documentées (hors service) peuvent voir un écart. Le HLE est explicitement sans octet BIOS (contrainte du dépôt).
- **CORRECTION** : aucune fonctionnelle exigée par la doc ; documenter que ces valeurs sont des observations US 1.00a (déjà le cas dans HLE.md), et éventuellement compléter les profils (HLE-01c). Effort S (doc). Test : déjà `test_saturn_hle_services` (valeurs épinglées).
- **RISQUE** : ajouter/corriger des valeurs observées peut changer le comportement de jeux qui les lisent ; pas de risque si on ne touche pas.

**HLE-01b — Lectures BIOS non publiées : 0 + `unknown_read` ; saut vers une adresse BIOS non servie → `SATURN_BAD_FETCH`**  
- **VERDICT : SANS OBJET** au regard de la doc (comportement interne de la ROM non documenté) ; impact réel faible/moyen hors doc
- **PREUVE CODE** : `saturn_hle_rom.c:57-65` : `if (physical < 0x40000000u) { ... if (s->hle->active && !s->bios) { unknown_read(s, p); if (p < 0x600u && out) *out = 0; } } return 0;` ; `saturn_hle_rom.c:25-35` `unknown_read` incrémente `unknown_reads` et journalise `"Saturn HLE: nothing at BIOS address %05x"` ; `saturn_bus.c:230-234` `hle_byte=0` puis repli `saturn_peek` renvoie 0 pour ces adresses hors bus ; `sh2.c:1600-1604` `c->stop = SATURN_BAD_FETCH` pour un fetch hors zone publiée.
- **PREUVE DOC** : ST-079B-R3 p. 6-8 et ST-162-R1 p. 7-13 listent les services et fonctions officiels (SYS_*, PER_*, BUP_*, services disque) ; aucune ne spécifie le contenu de la ROM hors ces points d’entrée ni ce que fait la console sur un saut arbitraire dans la ROM. ST-079B p. 6 : « The game will not start if the boot code cannot be recognized » (contrôle du boot code disque, pas des lectures internes).
- **IMPACT** : faible/moyen. La plupart des jeux passent par les services publiés ; un jeu qui appelle une routine BIOS interne non répertoriée (ou lit des tables/logo de la ROM) échoue ou lit 0 (cf. `bestentry` cité dans HLE.md qui lit la VRAM laissée par le BIOS). 
- **CORRECTION** : aucune reproduction de ROM permise ; si un service non publié est identifié par observation, l’ajouter comme handler C (pas des octets BIOS) avec test. Effort variable. Test : vérifier que les compteurs `unknown_reads/unknown_fetches` restent 0 sur les jeux de référence (déjà `test_saturn_hle`), et qu’un saut non servi s’arrête proprement.
- **RISQUE** : ajouter des handlers change le comportement des jeux qui tombaient en `BAD_FETCH` ; sinon nul.

**HLE-01c — Profils BIOS : 7 déclarés, variantes non validées, compteurs de boot US 1.00a pour tous**  
- **VERDICT : INCERTAIN** (non vérifiable contre la doc ; les profils EU/JP 1.01/etc sont déclaratifs, sans référence fournie)
- **PREUVE CODE** : `saturn_hle_profile.c:39-50,64-76,77-102` : `evidence = "family profile jp-1.00; revision marker variants to validate"`, `"family profile us-1.00a; revision marker variants to validate"`, `"PAL/Europe family descriptor; fields to validate against captures"` ; `version_marker`, `hash`, `helper_slots`, `scu_latch08`, `vector_masks`, `boot_dark_frames = 104, boot_intro_frames = 456, boot_security_frames = 128` identiques pour les 7 profils (seuls `name/area/area_mask/region_default` et le marqueur de version changent).
- **PREUVE DOC** : ST-079B-R3 p. 3 : « This manual supports the non-Japanese version of the SEGA S […]» ST-162-R1 p. 1-2 : disposition des vecteurs ; ST-040 (codes de zone) ne donne ni empreintes ni compteurs de trames. Aucune table de profils par révision n’est fournie.
- **IMPACT** : faible/moyen. La sélection par zone (`U` → us-1.00a, `J` → jp-1.00, `E` → eu-1.00) choisit le bon groupe ; mais les champs européens/japonais 1.01 et les compteurs de boot complet ne sont pas garantis, ce qui peut changer les vecteurs/latches ou la durée du boot HLE sur ces révisions. Les jeux joués en boot direct ne voient que le handoff.
- **CORRECTION** : capturer les zones de travail/vecteurs/timings sur chaque image BIOS réelle (hors dépôt) et remplir les champs ; tant que ce n’est pas fait, marquer les profils non validés dans l’interface et refuser un profil explicite non sûr (warning déjà présent). Effort M-L (collecte + tests). Test : `test_profiles` comparant chaque champ observé.
- **RISQUE** : moyen ; modifier les champs change le boot/les captures des profils concernés ; TAS full boot.

### 10.2 Services système, interruptions et bascule d'horloge

**HLE-02a — `SYS_CHGSYSCK` : durée 300 horloges / 3 trames (~50 ms) ou immédiate au lieu de ~100-110 ms**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_hle_sys.c:78-123` : `if (h->clock_wait) { ... if (frame - wait_frame < 3u) { s->extra_cycles += 256u; return HLE_RETURN_WAIT; } ... }` ; sinon `saturn_bus_write(SMPC+0x1f, 1, 0x1a/0x03/0x07/CKCHG); ... saturn_devices_tick(s, 300); saturn_smpc_set_clock(s, mode); saturn_bus_write(SMPC+0x1f, 1, 0); saturn_devices_tick(s, 300);` soit ~600 cycles maître (~21-22 µs) en mode par défaut, ou 3 trames (~50 ms) avec `SATURN_CLOCK_WAIT=1` ; dans `saturn_devices.c:1171-1184`, le CKCHG SMPC lui-même attend 3 VBlank-In (`smpc_done = cycles + (frame - phase) + (phase < active ? 2 : 3)*frame`).
- **PREUVE DOC** : ST-162-R1 p. 3 : « The clock change process time is about 110 ms, which includ […]» ; ST-169-R1 p. 30-31 (CKCHG352/CKCHG320) : « Execution Time … 100 msec + α ».
- **IMPACT** : moyen. Jeux qui mesurent la durée de la bascule (boucles, RTC, timers) ou attendent la fin réelle : écart de ~50-80 ms ; en mode par défaut, le service HLE retourne presque immédiatement alors que la console est en standby/NMI. Les autres jeux voient juste la nouvelle résolution.
- **CORRECTION** : `saturn_hle_sys.c:78-123` et `saturn_devices.c:1171-1184` : caler la durée sur ≥100 ms (100 ms + α) ou au moins sur le temps réel des resets ; garder `SATURN_CLOCK_WAIT` comme option TAS. Effort L (coordination avec les événements vidéo/FRT). Test : `test_saturn_hle_services.c:300-310` (`clock_change`) mesurer 3 trames/doc ; vérifier 100 ms.
- **RISQUE** : élevé sur TAS/synchronisation : les films Saturnus utilisent 3 VBlank (~50 ms) et le mode immédiat existe pour le HLE ; changer la durée décale tous les jeux qui basculent d’horloge. Option à conserver.

**HLE-02b — `SYS_CHGSYSCK` : reset partiel incomplet (pas de standby maître/WDT, FRT/SCI, VDP1 DRAM, SCSP)**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_hle_sys.c:101-114` n’écrit que RESDISA/SSHOFF/SNDOFF/CKCHG, `SCU+0xa8/0xb8/0xc4`, `$06000324`, `VDP2_REGS` (2 octets) ; `saturn_devices.c:1160-1184` fait `slave_on=0; saturn_snd_command(s,0); memset(vdp2_regs+0x00,0,2); memset(+0x0e,0,2); memset(+0x20,0,2); sh->irq_pending=0; scu_isource=0; poke32(SCU_IMS,0xbfff); video_phase %= line;` ; aucun reset de `vdp1`, `vram`, `scsp`, `sh2[0].onchip` FRT/SCI, ni passage en standby.
- **PREUVE DOC** : ST-162-R1 p. 3 : tableau « Reset Devices » : SCU → « Slave SH (OFF) » ; VDP1 → « DRAM (previous content destroyed) » ; VDP2 → « SCSP (OFF) » ; « Reset Devices : OFF or non guaranteed Devices : SCU, VDP1, VDP2, SCSI/SCC » ; « * Note Because master SH is in the standby mode during cloc […]» ; « VDP1, 2, SCSP: All previous settings are invalid. Must be reset. » ST-169-R1 p. 30-31 (CKCHG352/320 Remarks) : « VDP1, VDP2, SCU, SCSP: Default value during power on. Maste […]»
- **IMPACT** : moyen. Un jeu qui suppose VDP1/SCSP remis à zéro après bascule (registres, VRAM VDP1 détruite, DSP arrêté) garde l’ancien état ; l’horloge FRT/SCI n’est pas remise à zéro comme sur console ; les jeux qui se réinitialisent eux-mêmes ne voient rien, mais les autres peuvent avoir un affichage/son résiduel ou un timer FRT faux.
- **CORRECTION** : factoriser un `saturn_clock_change_reset(s)` appelé par le chemin SMPC et le chemin HLE : reset VDP1 (registres + VRAM selon modèle, ou au moins marquer VRAM non retenue), VDP2 complet (pas seulement TVMD/RAMCTL/BGON), SCSP (registres/slots/DSP ou SNDOFF+reset), SCU complet, FRT/SCI du maître remis à l’état reset (WDT) ; effort L. Test : remplir VDP1/SCSP/FRT, basculer, vérifier les valeurs par défaut ST-169.
- **RISQUE** : moyen/élevé ; les jeux qui réutilisaient implicitement l’état VDP1/SCSP après bascule pourraient changer ; TAS et captures vidéo.

**HLE-02c — NMI au maître absent dans le chemin HLE de `SYS_CHGSYSCK` (DÉFAUT OMIS PAR L’AUDIT + test mal cité)**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_hle_sys.c:101-114` : le CKCHG est écrit à `SMPC+0x1f` (l.104), puis `saturn_devices_tick(s,300)` (l.110, moins que les 3 trames programmées par `smpc_command` l.1184), puis `saturn_smpc_set_clock(s, mode)` (l.112) et `saturn_bus_write(SMPC+0x1f, 0)` (l.113) qui appelle `smpc_command(0)` et **remplace** la commande CKCHG en attente par MSHON (300 cycles) avant le tick l.114 ; `saturn_smpc_service` (`saturn_devices.c:672-675`) n’est donc jamais appelé pour CKCHG et `master_nmi_pending = 1` n’est jamais posé. `saturn_smpc_set_clock` (`saturn_devices.c:630-635`) ne touche pas NMI. Le test `m0boy/tests/saturn_hle_test.c:131-146` (`clock_change`) ne vérifie que `pc/sr/r6/$06000324` et le nombre de trames ; il ne teste pas le NMI (seul `test_saturn_hle_services.c:412-416` teste `$420` qui efface un NMI posé manuellement).
- **PREUVE DOC** : ST-162-R1 p. 3 : « NMI goes to its existed status after the process » et « NMI à la fin » ; ST-169-R1 p. 30-31 (CKCHG) : renvoi à la routine BIOS qui inclut le retour NMI. ST-077 n’en parle pas (c’est le SMPC).
- **IMPACT** : faible/moyen. Le service HLE est synchrone : l’appelant reçoit la main après bascule sans NMI, alors que la console passe par un NMI (utilisé par le BIOS pour reprendre ; un jeu qui compte sur un handler NMI pour terminer sa routine ou remettre son état peut différer). En pratique beaucoup de jeux appellent `SYS_CHGSYSCK` et continuent.
- **CORRECTION** : à la fin de `saturn_hle_sys_chgsysck`, soit laisser la commande CKCHG se terminer naturellement (sans l’écraser par 0) et laisser `saturn_smpc_service` poser `master_nmi_pending=1`, soit poser explicitement `s->state.master_nmi_pending = 1` selon le calendrier voulu ; effort S-M. Dépendance : ne pas déclencher le NMI avant le retour du service (sinon pile/handler). Test : appeler `SYS_CHGSYSCK`, vérifier que le NMI maître arrive (vecteur 11) au moment attendu, ou que le handler est invoqué.
- **RISQUE** : moyen ; un NMI prématuré/pendant le service HLE casserait les jeux ; à caler sur la référence Saturnus (qui attend le NMI pour sortir de veille).

**HLE-02d — `SYS_PCLRMEM` absent (pas de zone de 8 octets)**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_hle_core.c:16-83` : la liste `k_services[]` ne contient aucun handler `PCLRMEM` ; `saturn_hle_mem.c:128-223` ne réserve aucune zone de 8 octets persistante pour ce service ; `saturn_hle_sys.c` n’a pas de fonction correspondante ; `saturn_hle_rom.c:16-20` : `entries[10] = {0x360,0,0,0x364,0x368,0x36c,0,0,0x370,0}` (slot 9 = 0).
- **PREUVE DOC** : ST-162-R1 p. 7 (table des fonctions) : « Power On Clear Memory Operation — SYS_PCLRMEM — 7.1 » ; p. 13 : « Function: Operates Power On Clear Memory; Format: Uint8 *SY […]»
- **IMPACT** : faible. Peu de jeux utilisent `SYS_PCLRMEM` (mémoire de 8 octets liée au boot/NMI) ; un jeu qui l’appelle pour lire/écrire ces octets obtient une adresse invalide ou ne trouve pas le service.
- **CORRECTION** : réserver 8 octets dans une zone de travail/ROM non utilisée (ou un champ `SaturnHle` recopié en WRAM à une adresse fixe), initialisés à 0 au démarrage à froid, conservés à travers le NMI/relaunch selon doc ; ajouter un handler et l’entrée `k_services` à l’adresse observée sur ROM réelle (non donnée par ST-162-R1 ; à déterminer hors dépôt) ; effort S-M. Dépendance : adresse exacte du vecteur/table BIOS à identifier par observation.
- **CORRECTION TEST** : appel du service → pointeur WRAM valide, écrire 8 octets, lire ; redémarrage à froid → 0, NMI/relaunch → conservés.
- **RISQUE** : faible ; ajouter une zone WRAM peut modifier les adresses de travail si mal placée ; utiliser une plage libre/zone dédiée.

**HLE-02e — Association « slot public 9 / `$374` = `SYS_PCLRMEM` » (affirmation de l'audit)**  
- **VERDICT : RÉFUTÉ** (l’absence de `SYS_PCLRMEM` est confirmée en HLE-02d, mais l’adresse `$374` et le « slot 9 » ne sont pas démontrés par la doc et contredisent l’observation HLE.md)
- **PREUVE CODE** : `saturn_hle_core.c:27` : `{ 0x00000374u, "public_none", saturn_hle_sys_none, 0 }` et `saturn_hle_sys.c:321-325` : `int saturn_hle_sys_none(...) { s->sh->cpu.r[0] = 0xffffffffu; return HLE_RETURN_NORMAL; }` ; `saturn_hle_rom.c:18-20` : l’entrée 9 (offset `$5D8+36=$5FC`) du tableau public vaut `0`, pas `$374` ; `$374` est une adresse BIOS distincte.
- **PREUVE DOC** : ST-162-R1 p. 13 ne donne **aucune adresse** pour `SYS_PCLRMEM` ni pour les autres `SYS_*` ; ST-162-R1 p. 7 liste seulement les noms. HLE.md (doc interne, observation de la ROM US réelle) note : « `$374` rend -1 » et « La table publique `$0005D8–$0005FC` (cinq entrées, les autres mots sont nuls) ». Donc la valeur `$FFFFFFFF` de `$374` correspond à l’observation du vrai BIOS, et `$374` n’est pas prouvé être `SYS_PCLRMEM`.
- **IMPACT** : nul si on ne touche pas `$374` ; corriger `$374` en pointeur PCLRMEM risquerait de casser la correspondance observée avec la ROM US 1.00a.
- **CORRECTION** : ne pas modifier `$374` tant que l’adresse réelle de `SYS_PCLRMEM` n’est pas identifiée ; ajouter le service à sa vraie adresse (HLE-02d). Effort S. Test : comparer l’appel `$374` à l’observation ROM réelle (doit rester -1).
- **RISQUE** : si un jeu appelle `$374` en croyant à `SYS_PCLRMEM`, le comportement actuel est au moins celui observé sur la ROM US ; changer serait risqué.

**HLE-02f — Noms `SYS_GETUINT`/`SYS_GETSINT` inversés dans `k_services` (DÉFAUT COSMÉTIQUE OMIS PAR L’AUDIT)**  
- **VERDICT : CONFIRMÉ** (les comportements sont corrects, seuls les libellés/diagnostics sont inversés)
- **PREUVE CODE** : `saturn_hle_core.c:71-72` : `{ 0x06000774u, "SYS_GETUINT", saturn_hle_sys_getuint, 0 }, { 0x0600077cu, "SYS_GETSINT", saturn_hle_sys_getuint_default, 0 }` ; or `saturn_hle_sys.c:236-245` `saturn_hle_sys_getuint` lit la table VBR (comportement `SYS_GETSINT`, cf. commentaire `/* SYS_GETSINT: vector registered in the ordinary VBR table */`) et `saturn_hle_sys.c:247-260` `saturn_hle_sys_getuint_default` lit `$06000900 + idx*4` (comportement `SYS_GETUINT`) ; le test `test_saturn_hle_services.c` appelle par adresse `0x774` pour le VBR et `0x77c` pour la table SCU, donc le comportement passe.
- **PREUVE DOC** : ST-162-R1 p. 8-9 : `SYS_GETSINT` « Contents of the Num vector returned » (table VBR), `SYS_GETUINT` « registration contents of the SCU interrupt routine » (`$06000900 + vecteur×4`).
- **IMPACT** : nul (journalisation `DEEPEEL_SAT_HLELOG` et lisibilité seulement).
- **CORRECTION** : renommer les chaînes/fonctions dans `saturn_hle_core.c:71-72` et `saturn_hle_sys.c` (`getuint` ↔ `getsint`) ; effort S. Test : vérifier `saturn_hle_service_name(s, 0x774)` = `SYS_GETSINT`, `0x77c` = `SYS_GETUINT`.
- **RISQUE** : nul (aucun changement de comportement).

**Constat HLE-02g — Interruptions et dispatcher SCU (structure, table de masques, trampolines)**  
- **CONSTAT (pas un défaut, non compté)** — vérifié : `saturn_hle_mem.c:68-116` génère la table de 32 handlers (`HLE_HANDLER_TABLE` à `$06000A00`), la table de masques (`HLE_MASK_TABLE` `$06000A80`) avec `(rank>8?7:15-rank)<<20 | (0xffff & ~((1<<rank)-1))` (pour source 0 : `0x00F0FFFF`, source 1 : `0x00E0FFFE`, … ; conforme aux exemples ST-162-R1 p. 4-5 `0x00F0FFFF`, `0x00E0FFFE`, `0x00D0FFFF`, `0x0070FE00`), les trampolines de 6 octets `$06000840-$060008E8`, le dispatcher `$060008F4` (sauve R0-R7/PR/GBR, applique SR/masque, appelle, restaure) et `rte; nop` à `$0600094A`. Aucun défaut à corriger ici ; le test `test_saturn_hle.c:60-87` vérifie les mots `$A80-$AFC`, l’imbrication ≤1, la restauration SR/registres.
- **RISQUE** : nul.

**HLE-03a — Boot complet synthétique : pas de logo SEGA SATURN ni de texte de licence original**  
- **VERDICT : CONFIRMÉ** (écart fonctionnel assumé clean-room)
- **PREUVE CODE** : `saturn_hle_boot.c:40-218` : polices/écrans générés (`"HLE SYSTEM"`, `"HLE BIOS"`, `"GENERATED SECURITY SCREEN"`, `"NO BIOS IMAGE REQUIRED"`, `boot_security_progress`) ; aucun octet ni bitmap du logo Sega ; `boot_full_start` `l.222-232` met TVMD=0 et PC=`HLE_SLAVE_IDLE` ; `saturn_hle_boot_tick` `l.262-297` enchaîne 104/456/128 trames.
- **PREUVE DOC** : ST-079B-R3 p. 6 : « After resetting the SMPC, the SEGA SATURN logo is displayed […]» ; p. 6-7 : « The game will not start if the boot code cannot be recognized. » ST-040 p. 24 (1st Read File) : « Display of the SEGA logo license continues until reading of […]»
- **IMPACT** : faible pour les jeux (le démarrage aboutit au même état mémoire) ; moyen pour toute capture/vidéo de boot ou test visuel : l’écran diffère totalement du logo/notice Sega. Contrainte légale : ne pas embarquer les octets BIOS.
- **CORRECTION** : aucune reproduction d’octets Sega ; si besoin de fidélité visuelle, générer un écran neutre documenté (déjà le cas) ou laisser l’option d’image BIOS réelle. Effort nul/L (hors périmètre clean-room). Test : `test_full_boot` vérifie les trames et la restauration VDP2, pas le contenu graphique Sega.
- **RISQUE** : nul si on conserve ; toute tentative d’imiter le logo avec des octets extraits violerait la règle « aucun octet BIOS ».

**HLE-03b — Durées 104/456/128 trames calées sur US 1.00a pour tous les profils**  
- **VERDICT : INCERTAIN** (aucune durée n’est documentée par ST-079B/ST-040 ; ce sont des observations)
- **PREUVE CODE** : `saturn_hle_boot.c:22-23,35,48,61,74,87,100` : `.boot_dark_frames = 104, .boot_intro_frames = 456, .boot_security_frames = 128` pour les 7 profils ; `saturn_hle_boot.c:270-295` utilise ces champs.
- **PREUVE DOC** : ST-079B-R3 p. 6-7 : seule la durée minimale/maximale du logo licence est donnée (2 à 3,5 s, ST-040 p. 24) ; aucune valeur en trames pour le boot complet, et pas de valeurs par révision. Le dossier ne fournit pas de mesures par version.
- **IMPACT** : faible (le boot HLE est un mode optionnel ; en mode direct le boot est immédiat) ; moyen pour un TAS de boot qui utiliserait `SATURN_HLE_BOOT_FULL` sur une autre révision : durée fausse.
- **CORRECTION** : mesurer chaque révision réelle (hors dépôt) et remplir `boot_*_frames` par profil ; effort M (captures). Test : comparer les trames de changement de phase par profil.
- **RISQUE** : moyen sur TAS full boot et captures ; ne pas modifier les valeurs US sans référence.

**HLE-03c — Pas de lecteur CD/Multiplayer, pas de réglage d' heure ni de menus interactifs ; relance automatique du disque après `SYS_EXECDMP`**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_hle_sys.c:368-380` : `SYS_EXECDMP` pose `h->shell_entered = 1; h->relaunch = saturn_hle_disc_starts(h->image); ... pc = HLE_SLAVE_IDLE;` ; `saturn_hle_boot.c:234-260` `relaunch` : garde backup/smem/RTC/pads, appelle `saturn_boot`, puis `saturn_hle_boot_mode(... DIRECT)` ; `saturn_hle_boot.c:262-264` relance dès que `relaunch` est vrai à la trame suivante ; aucune machine à états de menus (Multiplayer/CD player) ni écran de réglage d’heure (le boot HLE force `smpc_time_set = 1` dans `seed_common` `l.332` et `hle_smpc_boot` `l.6`).
- **PREUVE DOC** : ST-079B-R3 p. 6 : « After resetting the SMPC, the SEGA SATURN logo is displayed […]» ; p. 8-11 : « Executing the Multiplayer », écran de réglage de l’heure, messages d’erreur ; ST-162-R1 p. 12 (SYS_EXECDMP) : « Starts and executes the CD Multiplayer. Does not return to […]»
- **IMPACT** : faible/moyen. Un jeu qui rend la main par `SYS_EXECDMP` ne tombe pas sur le lecteur CD mais sur une relance automatique du disque (écart visible pour l’utilisateur, pas pour le jeu qui a quitté) ; l’écoute de CD audio dans le Multiplayer est inaccessible ; le réglage de l’heure/langue n’est pas proposé. La partie « résultat observable du boot rapide » (en-tête/IP/premier fichier/PC/pile) reste conforme à ST-040/ST-079B.
- **CORRECTION** : implémenter un mini-lecteur/menu HLE ou au minimum un état « attente bouton A » après `SYS_EXECDMP` (le test `leaves` simule déjà le clic A via `$288`) ; effort L ; dépendance : input/SMPC et CD-DA. Test : `saturn_hle_test.c` `leaves` vérifie le redémarrage ; ajouter un test d’attente (pas de relance sans entrée).
- **RISQUE** : moyen/élevé sur TAS/automatisation : la relance immédiate est pratique pour les tests ; la remplacer par une attente casserait les runs automatiques et les films. À rendre optionnel.

**Constat HLE-03d — Boot rapide (en-tête, IP, premier fichier racine, PC/pile/VBR/SR, `SYS_EXECDMP`)**  
- **CONSTAT (pas un défaut, non compté)** — vérifié : `saturn_hle_cd.c:77-96` lit `ip_size = be32(header+0xe0)` ≤ `16*2048`, charge `SATURN_IP` (`0x06002000`), copie 256 octets à `$06000C00`, lit le premier fichier racine (`first_root_extent` saute les entrées directory `rec[25]&2` et fichiers multi-extents, charge à `first_addr = header+0xf0` ou `$060002B0`), lit `stack = be32(header+0xe8)` ; `saturn_hle_boot.c:375-380` fixe `pc = image->entry ? image->entry : SATURN_IP_ENTRY`, `r[15] = stack` ; `seed_common` fixe `r[15]=0x06002000` (sauf pile disque), `sr=0`, `vbr=0x06000000` (`saturn_hle_boot.c:330-332`). Conforme à ST-040 p. 27-29 (IP `1000H-8000H`, stack E8, 1st read address F0, 1st read file identifiant [2]) et ST-079B p. 6-7.
- **PREUVE DOC** : ST-040-R4 p. 29 : « STACK-M (Start address: E8H) … Transfer destination address […]» ; « IP SIZE (Start address: E0H) » ; « 1st READ ADDRESS (Start address: F0H) » ; p. 24-25 : « 1st Read File … file identifier [2] ».
- **IMPACT** : nul.
- **CORRECTION** : aucune. Test : `test_boot_services` / `test_disc_services` couvrent ces champs.
- **RISQUE** : nul.

**HLE-04a — Services disque : code de sécurité/licence supposé bon, pas de vérification du contenu**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_hle_cd.c:332-344` : `/* The system area must be a Saturn one, for the area of this console. A console also compares the security code with its own copy (-4) and the licence blocks of the areas (-8): those images are not here, both are taken as good. */` et `ip_check` ne vérifie que `is_system_area` (`SEGA SEGASATURN `) et la présence d’un caractère de zone (`l.339-341`), sans lire ni comparer le code de sécurité ; `disc_auth_start` (`l.230-245`) ne teste que la réponse CR2 de la commande CD `$0200/$E100` (`saturn_hle_cd.c:244-248`).
- **PREUVE DOC** : ST-040-R4 p. 24 (§4.4 Security Code) : « The security code is placed immediately after the SYSTEM ID […]» ; ST-079B-R3 p. 6 : « The game will not start if the boot code cannot be recognized. »
- **IMPACT** : nul pour les disques commerciaux valides (tous ont un code correct) ; moyen pour les disques non Saturn/contrefaits/corrompus ou les tests de sécurité (le HLE les accepterait). Aucun jeu commercial valide n’est pénalisé.
- **CORRECTION** : impossible de vérifier le vrai code sans en embarquer/observer une copie (clean-room) ; on peut au minimum vérifier la présence/format des blocs licence et un checksum ou table de hachages non copiés ? Effort L, risque juridique/clean-room. Test : disque avec code de sécurité corrompu doit être rejeté (si référence disponible).
- **RISQUE** : accepter des disques non conformes est plus permissif ; aucune régression sur jeux valides. TAS non concerné.

**HLE-04b — Contrôle de zone : un seul caractère dans 10 octets, pas de comparison du groupe de codes d'aire**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_hle_cd.c:339-341` : `int here = 0; for (unsigned i = 0; i < 10; i++) here |= saturn_bus_read(s, IP_BUFFER + 0x40u + i, 1) == (uint8_t)h->profile->area; if (!here) return -8;` ; `saturn_devices.c:1044-1057` et `saturn_hle_sys.c:36-53` / `saturn_hle_profile.c:166-179` lisent 16 octets `$40-$4F` et prennent le premier symbole de priorité `UJKEBTAL` ; aucun contrôle du « area code group » (ST-040 §4.5) ni du « corresponding area symbol ».
- **PREUVE DOC** : ST-040-R4 p. 27-28 (§4.4? Compatible Area Symbol) : « Compatible Area Symbol (Start address: 40H) … Number of cha […]» ; « Supplement: Hardware has "area symbols" information that di […]» ; p. 28-29 §4.5 : « Area codes are placed immediately after the security code… […]»
- **IMPACT** : faible. Les disques multi-zones valides sont reconnus ; un disque dont le groupe de codes d’aire ne correspond pas à la zone annoncée serait lancé quand même sur console il échouerait. Les octets `$4A-$4F` (hors des 10 caractères documentés) sont aussi scannés, ce qui pourrait produire une fausse détection si un disque non standard y place des lettres.
- **CORRECTION** : limiter le scan à `$40-$49` (10 octets) dans `saturn_devices.c:1054`, `saturn_hle_sys.c:46`, `saturn_hle_profile.c:175` et `saturn_hle_cd.c:340` ; vérifier le groupe de codes d’aire pour la zone profile (nécessite de connaître/extraire les fichiers SYS_ARE?.OBJ, non fournis ?). Effort M. Test : disque `U` avec `$4A='U'` ne doit pas être accepté comme `U` ; disque `JT` accepté en J et T ; disque zone incompatible → `-8`.
- **RISQUE** : faible ; restreindre à 10 octets est conforme ; le code d’aire supplémentaire pourrait rejeter des disques homebrew non conformes.

**HLE-04c — « Lecture de l'IP limitée aux 16 secteurs de tête et au premier fichier racine »**  
- **VERDICT : RÉFUTÉ** (ce sont les limites documentées du format Saturn, pas une limitation du HLE)
- **PREUVE CODE** : `saturn_hle_cd.c:82-92` : `const uint32_t ip_size = be32(header + 0xe0); if (!ip_size || ip_size > 16u * 2048u) return 0; ... if (first_root_extent(image, &lba, &size)) { ... load_range(...) }` ; `saturn_hle_cd.c:279-329` `ip_poll` lit `count = 16 - skip` secteurs (l.283 `if (skip > 14u) return CD_BAD_SKIP`) et cherche `SEGA SEGASATURN ` avec glissement de 0x800 octets (l.303-328) ; `first_root_extent` (`l.41-68`) parcourt le répertoire racine et prend la première entrée non répertoire (`rec[25]&2` sautée), fichier simple (`rec[25]&0x80`/`rec[26]`/`rec[27]` = 0).
- **PREUVE DOC** : ST-040-R4 p. 29 : « IP SIZE (Start address: E0H) … 1000 ~ 8000H » (soit 8 Kio = 16 secteurs de 2048 octets au maximum) ; p. 24-25 : « 1st Read File … the file read by the boot system (file iden […]» ; p. 29 : « 1st READ ADDRESS … Transfer destination address of files tr […]» ; §4.8 p. 30 : « The IP size can be created within a range of the minimum se […]»
- **IMPACT** : nul : le HLE couvre exactement le format documenté (IP ≤16 secteurs, premier fichier racine).
- **CORRECTION** : aucune. Test : déjà `test_disc_services` ; ajouter un cas IP de 16 secteurs et un cas fichier racine >1 secteur.
- **RISQUE** : nul.

**HLE-04d — « Temps de réponse = observations mesurées (`cd_wait` 256 cyc […]»**  
- **VERDICT : RÉFUTÉ en grande partie** (`cd_wait` est la cadence de réentrée pour laisser passer les interruptions, pas le modèle de temps ; les temps réels viennent du bloc CD émulé)
- **PREUVE CODE** : `saturn_hle_cd.c:206-221` : `unsigned *saturn_hle_step(...) ... static int cd_wait(Saturn *s) { s->extra_cycles += 256u; return HLE_RETURN_WAIT; }` ; les services disque attendent les indicateurs du bloc CD (ex. `l.247-248 if (!(saturn_bus_read(s, CD_HIRQ, 2) & HIRQ_FILE_DONE)) return cd_wait(s);` ; `l.349-354` etc.) ; le bloc CD `saturn_cd.c` fournit les délais (secteur `75264` horloges CD `l.312-315`, `cd_clocks`, `REPORT`/HIRQ) et les timings des commandes. Seule exception : `saturn_hle_cd.c:471-478` `mpeg_rom` attend `290/316` trames (observation du délai d’abandon de la carte MPEG) et `mpeg` ; `ip_check`/`disc_auth` utilisent les réponses du bloc CD.
- **PREUVE DOC** : ST-162-R1/CD ST-162-062094 : la doc du bloc CD ne fournit pas de table de temps de service HLE (c’est le BIOS qui séquence les commandes) ; ST-162-062094 p. 13 (?) donne les cadences générales : « (a) A maximum of 30 commands can be issued within 6.7 ms… 60 commands within 16.7 ms » et p. 33-39 les états ; ces délais sont dans `saturn_cd.c` (75264 horloges CD pour 6,7 ms, 187065 pour le rapport périodique), pas dans `cd_wait`.
- **IMPACT** : nul/faible ; les temps de lecture/seek observés par un jeu passent par `saturn_cd.c` (déjà comparés aux manuels/observations) ; `cd_wait` ne fausse que la granularité de polling (256 cycles ≈ 9 µs) sans changer l’ordre.
- **CORRECTION** : aucune ; documenter que 256 est un pas de réentrée, et que les seuls délais HLE propres sont les 290/316 trames MPEG et les attentes de NMI (HLE-02). Test : vérifier que les réponses HLE suivent `HIRQ` du bloc CD (déjà `test_disc_services`).
- **RISQUE** : nul.

**HLE-04e — `SYS_CHKMPEG` et `MPEG_ROM` répondent « absent » par défaut (présence via profil/`DEEPEEL_HLE_MPEG`)**  
- **VERDICT : SANS OBJET** (carte MPEG optionnelle, non présente sur une console nue ; le HLE fournit le cas absent et une option d’émulation de présence)
- **PREUVE CODE** : `saturn_hle_cd.c:469` : `int saturn_hle_cd_chkmpeg(...) { return answer(s, h->mpeg_present ? 0 : CD_NO_MPEG_CARD); }` ; `l.471-478` `mpeg_rom` rend `CD_NO_MPEG_ROM` (-92) après 290/316 trames ; `h->mpeg_present = p->mpeg_present || getenv("DEEPEEL_HLE_MPEG")...` (`saturn_hle_boot.c:321?` / `seed_common`).
- **PREUVE DOC** : ST-079B/ST-162 ne décrivent pas de carte MPEG obligatoire ; ST-162-R1 p. 7-13 ne cite `SYS_CHKMPEG` que comme service lié au lecteur ; le dossier ne fournit pas de spécification matérielle de la carte MPEG (seule ST-240 concerne le DSP SCU, pas MPEG). Une console sans carte répond « absent ».
- **IMPACT** : nul pour les jeux sans carte MPEG (cas normal) ; un jeu Video CD/MPEG avec carte n’est pas émulé (hors matériel standard).
- **CORRECTION** : aucune ; option `DEEPEEL_HLE_MPEG=1` déjà là pour simuler la présence, sans décodage réel. Test : `test_boot_services` vérifie -31 par défaut et 0 avec la variable.
- **RISQUE** : nul.

### 10.3 Pilote son HLE et bibliothèques de périphériques

**HLE-05a — Commandes son ST-166 absentes : 07 (tempo), 09 (MIDI), 0A/0B (analyse volume), 0C (DSP STOP), 0D (SOUND ALL OFF), 85/86/8A (PCM stream)**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_hle_sound.c:98-103` : `dispatch[] = { {0x01,0},{0x02,1},{0x03,2},{0x04,3},{0x06,4},{0x10,4},{0x08,5},{0x05,10},{0x0e,11},{0x83,12},{0x87,13},{0x88,14},{0x80,6},{0x81,7},{0x82,8},{0x89,9} }` ; rien pour `0x07,0x09,0x0A,0x0B,0x0C,0x0D,0x85,0x86,0x8A` ; le défaut (`l.109-112`) efface le bloc de commande (`clr.b (a6)`) et passe au suivant sans effet.
- **PREUVE DOC** : ST-166-R4 p. 24-25, table « Sound Control Commands » : `07 TEMPO CHANGE` (P3-P4 ±…) ; `09 MIDI DIRECT CONTROL` ; `0A VOLUME ANALYZE START` ; `0B VOLUME ANALYZE STOP` ; `0C DSP STOP` ; `0D SOUND ALL OFF` « (stops all play slots) » ; `85 PCM START` (canaux, niveau/pan/effet/pitch) ; `86 PCM STOP` ; `8A PCM PARAMETER CHANGE` ; `00 Reserved` ; `8B-FF Reserved`. ST-081-R5 p. 32-34 donne les mêmes commandes avec paramètres.
- **IMPACT** : moyen/faible. `0D SOUND ALL OFF` ignoré est le plus visible : les voix continuent après un « tout arrêter » (extinction/menu) ; `85/86/8A` : pas de PCM stream (voix/dialogues) ; `07` : tempo figé ; `0A/0B` : analyse de volume non mise à jour ; `09` : MIDI sans matériel mais un jeu pourrait l’utiliser ; `0C` : sans effet sur la synthèse HLE. La musique ordinaire (01-04, 05, 08, 0E, 83, 87, 88, 80-82) fonctionne.
- **CORRECTION** : implémenter ces commandes dans le programme 68000 généré (`saturn_hle_sound.c:86-263`) et/ou la synthèse (`saturn_hle_sound_mix` l.833-1019) : `0D` → handler `l_stopall` existant ; `07` → état tempo ; `0A/0B` → drapeaux et compteurs de volume par bande ; `85/86/8A` → flux PCM (adresse/taille/pitch/boucle) ; `09` → ack sans sortie ; `0C` → flag DSP. Effort M (≈150-250 lignes). Dépendance : sémantique exacte de ST-166/ST-081 (blocs de données PCM stream). Test : par commande, vérifier l’acquittement (bloc remis à 0), l’effet sur `ram[$780]`/voix, et le comportement de `0D`.
- **RISQUE** : moyen ; activer `0D` et PCM stream change la musique/les voix des jeux HLE (fidélité accrue mais audio et TAS modifiés) ; `0A/0B` peut ajouter des écritures mémoire.

**HLE-05b — `06` et `10` traités comme « tout arrêter »**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_hle_sound.c:100` : `{ 0x06, 4 }, { 0x10, 4 }` ; handler 4 = `l_stopall` (`l.140-147` : boucle `clr.w (a2); addq.l #2,a2; dbra d7` sur `$780`, arrête les 8 voix) ; `l.140-147` ; aucun traitement de fade.
- **PREUVE DOC** : ST-081-R5 p. 32 : « Fade Out — 06 — P1 0-7 sound control number; P2 0-15 sequen […]» ; ST-166-R4 p. 23-25 (version 3.03, historique p. 23) : « Deleted the FADE IN/FADE OUT command and changed the fadein/fadeout… » ; la table ST-166 p. 24 ne liste ni `06` ni `10` (codes non attribués dans cette version : `00` Reserved, `01-05`, `07`, `08`, `09`, `0A-0E`, `80-89`, `8B-FF Reserved` — `06` et `10` ne sont pas dans la liste, donc réservés/libres pour commandes projet). ST-166 p. 23 : « unused command codes may be allocated as required. Commands […]»
- **IMPACT** : moyen/faible. Un jeu écrit pour ST-081 v1.1 qui envoie `06` (Fade Out) voit toutes les voix coupées au lieu d’un fondu ; un jeu qui utilise `10` comme commande projet (autorisé par ST-166) subit l’arrêt de tout le son.
- **CORRECTION** : `saturn_hle_sound.c:98-103` : retirer `{0x10,4}` (le laisser acquitter sans effet, car réservé/projet), et pour `06` soit ne pas arrêter (acquitter comme réservé en v3.03) soit implémenter un fondu si l’on cible ST-081 v1.1 ; effort S. Test : envoyer `06` avec voix actives, vérifier qu’elles ne sont pas brutalement arrêtées (ou fade) ; `10` ne coupe rien.
- **RISQUE** : moyen ; des jeux utilisant `06` comme stop-all par accident ? Peu probable ; retirer l’arrêt peut laisser du son bloqué si un jeu utilisait `10` pour couper ; vérifier les jeux HLE.

**HLE-05c — Moteur de synthèse HLE synthétique (timbres/enchaînement différents du driver Sega)**  
- **VERDICT : CONFIRMÉ** (écart fonctionnel assumé clean-room)
- **PREUVE CODE** : `saturn_hle_sound.c:288-397` `sound_boot_state` génère 8 ondes à `$B200` et banques/séquences à `$C000` ; `l.833-1019` `saturn_hle_sound_mix` pilote les slots SCSP 0-7 avec ces ondes/paramètres simplifiés (`note = ram[0xc000 + ...] & 31; pitch = note*40 + bank*19 + voice*64;`, `wave = (bank + (song>>3) + effect) & 7`, timing `400000` cycles ≈ 14 ms par note, `l.871-1005`) ; `l.1020-1035` écho simple à 1024 échantillons si bit 3 de `$B151`.
- **PREUVE DOC** : ST-081-R5 §4 (format des données de tonnes/séquences) et ST-166-R4 p. 8-23 (interface, blocs, commandes) décrivent le protocole et les formats de données, pas un algorithme de synthèse exact ; le driver réel du BIOS est un programme 68000 (non fourni dans les manuels). ST-166 p. 24 : les commandes portent des numéros de banque/séquence/voix ; le rendu exact dépend du driver Sega.
- **IMPACT** : moyen. La musique et les sons des jeux utilisant le driver BIOS sont fonctionnels mais différents (timbres, enchaînement, effet) de la console ; les jeux qui chargent leur propre driver 68000 ne passent pas par la synthèse (`saturn_hle_sound_started` bascule `game_sound` si le vecteur/programme diffère, `l.265-281`).
- **CORRECTION** : reproduire le vrai driver nécessiterait ses octets (interdit clean-room) ; on peut améliorer le synthétiseur (respecter tempo/pitch/durées/effets) ou accepter l’écart documenté. Effort L. Dépendance : spécifications de données ST-081/ST-166 déjà exploitées ; oracle audio requis. Test : banc de comparaison audio par commande (existant partiel `test_sound_synth`).
- **RISQUE** : moyen ; toute amélioration change l’audio et les TAS ; ne pas modifier sans référence.

**HLE-06a — `PER_*` / `PER_SMPC_*` (System Library SMPC I/F) non servis dans `k_services`**  
- **VERDICT : INCERTAIN** (la doc définit l’API mais ne prouve pas qu’elle réside dans la ROM BIOS à des adresses fixes ; le HLE n’en fournit aucune)
- **PREUVE CODE** : `saturn_hle_core.c:55-68` ne liste que `PER_Init` (`$7D600`) et `PER_Entry` (`$7D660`) ; aucune entrée pour `PER_SMPC_*` ni `PER_GetPer/PER_GET_TIM/PER_GET_SYS/PER_GET_HOT_RES` ; `saturn_hle_per_entry` (`saturn_hle_bup.c:268-273`) renvoie toujours `0` ; `saturn_hle_per_init` (`l.259-266`) appelle en fait `bup_hle_init` (voir HLE-06b).
- **PREUVE DOC** : ST-162-R1 p. 33-37 (§7.1-7.2, SMPC I/F) : liste `PER_SMPC_MSH_ON … PER_SMPC_SET_TIM` (1-13), `PER_Init` (14), `PER_GetPer` (15), `PER_GET_TIM` (16), `PER_GET_SYS` (17), `PER_GET_HOT_RES` (18) avec leurs spécifications ; mais **aucune adresse ROM** n’est donnée pour ces fonctions (contrairement à BUP dont ST-162-R1 p. 39 dit « The library itself is compressed and stored in the boot ROM »). ST-162-R1 p. 16-22 décrit le protocole SMPC (handshake, IntBack) réalisé par la bibliothèque, probablement liée à l’application.
- **IMPACT** : faible/incertain. Les jeux qui appellent les fonctions via le SMPC direct (registres `$2010001F`, etc.) fonctionnent grâce à `saturn_devices.c` ; si un jeu appelle une adresse BIOS fixe `PER_*` non identifiée, le HLE ne la sert pas (BAD_FETCH). Comme les adresses ne sont pas documentées, l’écart est non vérifiable.
- **CORRECTION** : identifier par observation les points d’entrée BIOS réels (`PER_*`) et les ajouter à `k_services` ; en attendant, ne pas inventer d’adresses. Effort M-L. Test : jeux utilisant `PER_GET_SYS/TIM` via le BIOS (comparer avec `saturn_pad`/SMPC).
- **RISQUE** : ajouter des handlers à de mauvaises adresses peut masquer `BAD_FETCH` sans effet ; risque faible.

**HLE-06b — `$0007D600` : fonctions nommées `PER_Init`/`PER_Entry` mais implémentant `BUP_Init` (signature 3 arguments)**  
- **VERDICT : CONFIRMÉ** (incohérence de nommage : `$7D600`/`$7D660` étiquetés `PER_Init`/`PER_Entry` implémentent la signature BUP_Init ; voir HLE-06c pour l’affirmation « PER_Init réaffecté »)
- **PREUVE CODE** : `saturn_hle_core.c:55-56` : `{ 0x0007d600u, "PER_Init", saturn_hle_per_init, 0 }, { 0x0007d660u, "PER_Entry", saturn_hle_per_entry, 0 }` ; `saturn_hle_bup.c:259-266` `saturn_hle_per_init` appelle `bup_hle_init(s)` ; `bup_hle_init` `l.230-257` lit `c->r[4]` (library), `c->r[5]` (work), `c->r[6]` (config) et écrit une table de 11 pointeurs `$7D700+2n`. Or `BUP_Init(Uint32 *libaddr, Uint32 *workbuff, BupConfig conf[3])` a exactement 3 arguments (ST-162-R1 p. 43), tandis que `PER_Init(PerKind kind, PerNum num, PerId id, PerSize size, Uint32 work[n], Uint8 v_blank)` en a 6 (ST-162-R1 p. 35).
- **PREUVE DOC** : ST-162-R1 p. 43 `BUP_Init` : « BUP_Init(Uint32 *libaddr, Uint32 *workbuff, BupConfig conf[ […]» ; p. 35 `PER_Init` : « PER_Init(PerKind kind, PerNum num, PerId id, PerSize size, […]».
- **IMPACT** : nul si `$7D600` est réellement `BUP_Init` dans la ROM (le code fait alors la bonne chose, seule l’étiquette est fausse) ; si `$7D600` était `PER_Init`, le HLE exécuterait la mauvaise fonction (lit R4/R5/R6 comme adresses/pointeurs et non kind/num/id, échoue souvent en r0=8) — mais HLE.md indique que NiGHTS appelle ce service et que les jeux tournent, ce qui suggère que le vrai rôle observé est bien l’init BUP.
- **CORRECTION** : renommer les handlers/chaînes `PER_Init`/`PER_Entry` en `BUP_Init`/`BUP_Entry` (ou vérifier l’adresse réelle de `PER_Init` par observation ROM) ; effort S (logs/doc). Test : `saturn_hle_service_name(s, 0x7d600)` ; test d’appel BUP_Init déjà présent (`test_saturn_hle.c:226`).
- **RISQUE** : nul en renommage ; ne pas changer l’adresse sans preuve ROM.

**HLE-06c — Affirmation « PER_Init réaffecté à l’initialisation BUP »**  
- **VERDICT : INCERTAIN**
- **PREUVE CODE** : `saturn_hle_core.c:55-56` étiquette `$7D600` « PER_Init » et `$7D660` « PER_Entry » ; `saturn_hle_bup.c:230-266` : le handler de `$7D600` lit `c->r[4]`/`c->r[5]`/`c->r[6]` comme `libaddr/workbuff/conf` et remplit une table de 11 pointeurs `$7D700+2n`, ce qui correspond à `BUP_Init` (3 arguments) et non à `PER_Init` (6 arguments). Aucune trace d’une adresse ROM de `PER_Init` dans le dépôt hors cette étiquette.
- **PREUVE DOC** : ST-162-R1 p. 43 `BUP_Init(Uint32 *libaddr, Uint32 *workbuff, BupConfig conf[3])` ; p. 35 `PER_Init(PerKind kind, PerNum num, PerId id, PerSize size, Uint32 work[n], Uint8 v_blank)` ; ST-162-R1 p. 33-37 ne donne aucune adresse ROM pour `PER_Init`. HLE.md indique que `$7D600` est appelé par NiGHTS et que la zone de travail observée pointe `$358/$35C = $7D600/$7D660`.
- **IMPACT** : faible/incertain ; si `$7D600` est `BUP_Init` sur la ROM réelle (ce que suggère la signature et l’observation), il n’y a pas de « réaffectation » mais seulement un mauvais nom ; si c’était réellement `PER_Init`, le HLE exécuterait la mauvaise fonction (lit des paramètres incompatibles) et échouerait à initialiser IntBack.
- **CORRECTION** : trancher par observation de la ROM réelle (adresse de `PER_Init` et de `BUP_Init` hors dépôt) puis renommer/ajouter le service manquant ; effort S (renommage) / M (service PER_Init). Test : appeler `$7D600` avec des arguments `PER_Init` et `BUP_Init` et comparer aux observations ROM.
- **RISQUE** : moyen si on déplace `$7D600` ; ne pas changer sans preuve.

---

## Section 11 — Sauvegarde et cartouches

### 11.1 Sauvegarde interne et NVRAM

**BUP-01a — « Formatage systématique au reset donc `BUP_UNFORMAT` jamais renvoyé »**  
- **VERDICT : RÉFUTÉ** (le chemin `BUP_UNFORMAT` existe avec une NVRAM effacée ; le formatage à l’allumage correspond à l’initialisation automatique décrite par ST-079B et à la référence TAS)
- **PREUVE CODE** : `saturn_bus.c:175-177` appelle `saturn_format_backup(s)` au reset ; mais `saturn_nvram.c:22-45` `saturn_nvram_load` relit ensuite le fichier NVRAM et **écrase** `state.backup` octet par octet (`l.43` `for (...) saturn_poke(r, 0x00180000u + i, backup[i])`) ; or `saturn_hle_bup.c:232-234` `bup_storage` vérifie l’en-tête à chaque appel : `for (i=0; i<BUP_BLOCK_SIZE; i++) if (saturn_bus_read(s, BUP_RAM + i*2u + 1u, 1) != bup_header_byte(i)) { c->r[0] = 2; return 1; }`. Avec un fichier NVRAM dont la sauvegarde est vierge (`$FF`), `BUP_Stat` renvoie donc 2 (`BUP_UNFORMAT`). Avec un fichier absent, `saturn_nvram_load(..., format_if_missing)` (`l.27`) formate — comme le BIOS/la console qui initialise à la première utilisation.
- **PREUVE DOC** : ST-162-R1 p. 39-40 : exemple de programme : `BUP_Init(...); if(BUP_Stat(0, &sttb)==BUP_UNFORMAT) { BUP_Format(0); }` (l’erreur est prévue par l’API) ; ST-079B-R3 p. 4-5 : « Because initialization is done automatically when first usi […]» (l’auto-initialisation à la première utilisation est documentée).
- **IMPACT** : nul en pratique ; un jeu qui teste `BUP_UNFORMAT` sur une NVRAM vierge persistée reçoit bien l’erreur, et sur une NVRAM neuve la console réelle formate aussi à la première utilisation.
- **CORRECTION** : aucune ; si l’on voulait que le reset laisse toujours la mémoire vierge, ne pas formater au reset et laisser `BUP_Init`/premier accès le faire — mais cela changerait le comportement par défaut (les jeux qui ne formatent pas verraient `UNFORMAT` et pourraient échouer si le BIOS réel formate avant). Test : fournir une NVRAM de 64 Kio à `$FF`, vérifier `BUP_Stat` = 2 puis `BUP_Format` = 0 ; sans fichier, vérifier 0.
- **RISQUE** : faible ; ne pas retirer le formatage par défaut sans vérifier les jeux.

**BUP-01b — Comportement de `$00190000-$001FFFFF` non documenté**  
- **VERDICT : SANS OBJET** (région « External Area 1 » nommée mais non décrite par ST-097 ; contenu non vérifiable)
- **PREUVE CODE** : `saturn_bus.c:44` : `REGION(R_BACKUP, 0x00180000u, backup, 0, 0)` (taille 64 Kio) ; `bus_offset` `l.76-80` renvoie 0 hors région ; `sh2.c:943` et `l.1236` testent `bup - 0x00180000u < 0x00080000u` (512 Kio) pour la parité (`byte=0xFF` aux adresses paires, écriture paire ignorée) et les temps d’accès (`l.1074,1230`) alors que seule `$180000-$18FFFF` est mappée.
- **PREUVE DOC** : ST-097-R5 p. 4, carte mémoire : `00180000H` « Backup-RAM Region 64 Kbyte » jusqu’à `00190000H` ; `00190000H ~ 00200000H` : « External Area 1 Region ». Aucune description du contenu ni du comportement matériel de l’External Area 1 dans le dossier.
- **IMPACT** : nul pour les jeux valides (accès uniquement à `$180000-$18FFFF`) ; un accès à `$190000+` lit 0 (ou FF pair) au lieu de ce que ferait le bus externe, non documenté.
- **CORRECTION** : aucune sans doc ; éventuellement réduire le test de parité/temps à `$10000` pour ne pas appliquer le comportement backup à l’external area (changement neutre pour jeux valides). Effort S. Test : accès `$00190000` pair/impair, documenter 0/FF.
- **RISQUE** : nul.

**BUP-01c — Pas de sauvegarde jeu sur disque/CD-R ; cartouche backup externe hors NVRAM**  
- **VERDICT : SANS OBJET** (copie CD-R sans spécification Sega ; la cartouche externe non persistée est traitée en BUP-01d et CART-01b)
- **PREUVE CODE** : `saturn_nvram.c:78-92` `write_nvram` n’écrit que `smem[4]`, `rtc[7]`, `time_set`, `backup[0x10000]` ; `saturn_bus.c:197-212` `backup_ram[0x80000]` statique (cartouche) n’est jamais sauvegardé ; `saturn_hle_bup.c` n’expose que device 0.
- **PREUVE DOC** : ST-162-R1 p. 39-40 décrit la sauvegarde interne et les devices 0/1/2 ; ST-079B p. 4-5 mentionne seulement « copying backup memory » dans l’écran de gestion (pas de CD-R) ; aucune des références ne décrit d’écriture de sauvegarde sur CD/CD-R.
- **IMPACT** : nul pour la copie CD-R (non documentée/non supportée par le matériel Saturn standard) ; faible pour la cartouche backup (option `DEEPEEL_SAT_CART=backup`, sauvegardes perdues à la fermeture ; voir CART-01a).
- **CORRECTION** : aucune pour la copie CD-R (non documentée/non supportée par le matériel Saturn standard) ; voir BUP-01d pour la cartouche. Test : aucune action CD-R.
- **RISQUE** : nul pour le CD-R.

**BUP-01d — Cartouche de sauvegarde externe absente de la NVRAM**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_bus.c:197-212` : `static uint8_t backup_ram[0x80000];` (cartouche CS1) n’est jamais inclus dans `saturn_nvram_save` ; `saturn_nvram.c:78-86` `write_nvram` n’écrit que `smem[4]`, `rtc[7]`, `time_set`, `backup[0x10000]` ; `saturn_nvram_load` `l.40-43` ne restaure que ces champs.
- **PREUVE DOC** : ST-162-R1 p. 40 : device 1 « memory cartridge or parallel interface » (sauvegarde externe) ; ST-169 §2.4 p. 39-44 et §2.5 p. 45-47 ne portent que sur SMEM/RTC de la console ; la persistance d’une cartouche externe n’est pas décrite par le format NVRAM propre au dépôt (rappel : la NVRAM fichier est un choix du dépôt).
- **IMPACT** : faible (option `DEEPEEL_SAT_CART=backup` seulement ; sans option, pas de cartouche, rien à sauvegarder ; avec option, perte des données cartouche à la fermeture).
- **CORRECTION** : ajouter un champ `backup_cart[0x80000]` au format NVRAM (ou fichier séparé) et le lire/écrire quand `DEEPEEL_SAT_CART=backup` ; effort S-M ; incrémenter la version de magie `DPSATNV`. Test : activer l’option, écrire dans `$04000000+`, sauvegarder, recharger, relire.
- **RISQUE** : faible ; format NVRAM étendu (compatibilité rétro à assurer) ; TAS non concerné.

### 11.2 Bibliothèque BUP émulée (HLE)

**BUP-02a — Seule la mémoire interne (device 0) est servie ; pas de device 1/2, pas de `BUP_NON`**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_hle_bup.c:223` : `if (c->r[4] != 0) return 0;` (dans `bup_storage`) ; `saturn_hle_bup_entry` `l.288-292` : si `bup_storage` échoue et fonction ≠9/10, `c->r[0] = 8;` ; aucun code pour `BUP_NON` (le device 1 cartouche n’existe que hors BUP, `saturn_bus.c:194-212`).
- **PREUVE DOC** : ST-162-R1 p. 44 (`BUP_SelPart`, `BUP_Format`, `BUP_Stat`) : « device : device number — 0: built-in memory; 1: memory cart […]» ; p. 45-46 : codes « BUP_NON : not connected », « BUP_WRITE_PROTECT : write protected », « BUP_UNFORMAT : not formatted ».
- **IMPACT** : faible/moyen. Les jeux qui utilisent la sauvegarde interne (cas majoritaire) fonctionnent ; un jeu qui sonde la cartouche mémoire/interface parallèle (device 1) ou l’interface série (device 2) reçoit 8 au lieu de `BUP_NON` et peut afficher une erreur/mauvaise branche ; avec `DEEPEEL_SAT_CART=backup`, la bibliothèque BUP ne voit pas la cartouche branchée.
- **CORRECTION** : `saturn_hle_bup.c:223` : gérer `device 1` si la cartouche backup est branchée (même format de blocs sur `backup_ram`), sinon renvoyer le code numérique exact de `BUP_NON` (valeur observée sur ROM réelle, non tabulée par ST-162-R1) ; `format/stat/write/read/delete/dir/verify` idem ; effort M (≈80-120 lignes). Test : `BUP_SelPart(1,0)`/`BUP_Stat(1)` sans cartouche → code `BUP_NON` ; avec `DEEPEEL_SAT_CART=backup` → succès et données lues/écrites dans la cartouche.
- **RISQUE** : moyen ; changer le code d’erreur pour device 1/2 peut modifier la branche prise par des jeux de gestion de sauvegarde ; tester sur jeux.

**BUP-02b — `BUP_SelPart` accepte n'importe quelle partition et renvoie toujours 0**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_hle_bup.c:231` : `if (function == 1) { c->r[0] = 0; return 1; }` après le rejet `c->r[4] != 0` ; `r5` (numéro de partition) n’est jamais lu ; la mémoire interne n’a qu’une partition (1) selon `bup_hle_init` `l.244-253` (`config` : unité 1, partition 1).
- **PREUVE DOC** : ST-162-R1 p. 44 : « BUP_SelPart(Uint32 device, Uint16 num) … num : partition nu […]» ; p. 41-42 : `BupConfig` donne le nombre de partitions par device.
- **IMPACT** : faible. Un jeu valide utilise la partition 0 ; seul un appel hors bornes (num ≥1 sur la mémoire interne) devrait échouer et réussit ici, puis accède à la partition 0.
- **CORRECTION** : `saturn_hle_bup.c:231` : lire `num = c->r[5] & 0xffff` et renvoyer l’échec si `num != 0` pour device 0 (une seule partition) ; effort S. Test : `BUP_SelPart(0,0)` → 0 ; `(0,1)` → non nul.
- **RISQUE** : faible ; si un jeu appelle par erreur une partition 1 en croyant qu’elle existe, il verra maintenant l’erreur (comme sur console).

**BUP-02c — `BUP_WRITE_PROTECT` non géré**  
- **VERDICT : SANS OBJET** (la doc liste le code mais ne décrit pas de mécanisme de protection en écriture pour la mémoire interne)
- **PREUVE CODE** : `saturn_hle_bup.c:225-234` : `BUP_Format`, `BUP_Stat`, `BUP_Write`/`Delete` ne testent aucun drapeau/protection ; aucun état de write-protect dans `Saturn`/HLE.
- **PREUVE DOC** : ST-162-R1 p. 45 (`BUP_Format`) et p. 46 (`BUP_Write`) listent « BUP_WRITE_PROTECT : write protected » parmi les valeurs de retour possibles ; p. 40/41 : aucune broche/commande de protection n’est décrite pour le device 0 (mémoire interne), ni comment l’activer.
- **IMPACT** : nul/faible ; sur mémoire interne standard, il n’y a pas de commutateur de protection documenté ; le code ne peut jamais être renvoyé.
- **CORRECTION** : aucune sans doc ; si un device externe avec protection est ajouté (CART-01a), prévoir le drapeau. Effort S.
- **RISQUE** : nul.

**BUP-02d — Valeurs numériques des codes d'erreur (2, 4, 5, 6, 7, 8) observées, non tabulées par ST-162-R1**  
- **VERDICT : SANS OBJET** (la doc ne donne que les noms symboliques ; l’observation ROM est la seule référence possible)
- **PREUVE CODE** : `saturn_hle_bup.c:87` (`c->r[0] = 8;` broken/overlap), `l.123` (`c->r[0] = 4;` size/full), `l.126` (`6`), `l.129` (`5`), `l.162` (`7`), `l.234` (`2` UNFORMAT) ; `l.288-291` (`8` générique).
- **PREUVE DOC** : ST-162-R1 p. 45-47 : seuls les noms `BUP_NON`, `BUP_UNFORMAT`, `BUP_WRITE_PROTECT`, `BUP_FOUND`, `BUP_NOT_FOUND`, `BUP_BROKEN`, `BUP_NO_MATCH` sont cités ; aucune valeur numérique.
- **IMPACT** : nul vis-à-vis de la doc ; risque réel si un code observé diffère de la ROM réelle (un jeu compare le code au constant de `sega_bup.h`). HLE.md indique des observations US 1.00a ; une vérification croisée JP/EU serait utile.
- **CORRECTION** : aucune ; conserver les observations et ajouter un test par code sur les jeux/observations, ou documenter dans le code que ces nombres viennent de la ROM US (déjà partiellement). Effort S (doc).
- **RISQUE** : modifier ces nombres casserait les jeux qui comparent ; ne pas changer sans oracle.

**BUP-02e — Format de bloc (64 octets, 4 réservés, en-tête 30 octets, chaînage 16 bits) non détaillé par ST-162-R1**  
- **VERDICT : SANS OBJET** (détail d’implémentation de la bibliothèque, non contractuel dans le manuel qui ne décrit que l’API et les structures C)
- **PREUVE CODE** : `saturn_hle_bup.c:11-14` : `BUP_BLOCK_SIZE 64`, `BUP_BLOCKS 512` ; `l.27-33` `bup_address` utilise `block[offset/60] * 64 + 4 + offset%60`, index impair `*2+1` ; `l.51-67` `bup_chain` lit le chaînage à `30 + 2*(count-1)` et la taille en `26..29`.
- **PREUVE DOC** : ST-162-R1 p. 40-42 décrit `BupConfig`, `BupStat`, `BupDir`, `BupDate` (champs C) et p. 43-... les fonctions BUP ; aucune description du format brut des blocs/secteurs de la mémoire de sauvegarde.
- **IMPACT** : nul pour les jeux (ils passent par l’API BUP) ; peut importer pour la compatibilité avec des fichiers de sauvegarde réels/autres émulateurs, hors spécification Sega du dossier.
- **CORRECTION** : aucune ; si un format de fichier NVRAM compatible matériel est souhaité, documenter le format observé et tester l’interopérabilité (hors doc). Effort S (doc).
- **RISQUE** : nul.

### 11.3 Cartouches

**CART-01a — Cartouche de sauvegarde CS1 optionnelle : adressage/ID `$21` hors doc, non intégrée à BUP/NVRAM**  
- **VERDICT : SANS OBJET** (adressage/ID `$21` hors documentation Sega fournie, choix volontaire Saturnus ; l’intégration BUP/NVRAM manquante est traitée en CART-01b)
- **PREUVE CODE** : `saturn_bus.c:194-212` : `static uint8_t backup_ram[0x80000];` commentaire « The 4 Mbit backup memory cartridge Saturnus plugs in by def […]» ; `backup_read` `l.208-212` ; lecture paire/ID `l.250-254` ; écriture `l.421-424` ; `saturn_hle_bup.c:223` rejette device 1 ; `saturn_nvram.c:78-86` n’inclut pas `backup_ram`.
- **PREUVE DOC** : ST-162-R1 p. 40 : « 1: memory cartridge or parallel interface » et p. 39 : la bibliothèque BUP doit servir d’accès aux devices de sauvegarde, cartouche externe comprise ; aucune spécification Sega dans le dossier ne donne l’adresse CS1 de la cartouche de sauvegarde, l’ID `$21`, ni l’encodage demi-octets impairs (ST-TECH-46 décrit une cartouche de données ROM en CS0 `$22000000`, pas une cartouche de sauvegarde CS1). ST-097 §1.2 p. 4 cite CS1 16 Mio sans détail de cartouche sauvegarde.
- **IMPACT** : faible. Par défaut la console a un emplacement vide (`DEEPEEL_SAT_CART` non défini → `$FF`), ce qui est conforme à une console nue et à la mesure NiGHTS (SYNC.fr.md:7511-7517) ; avec l’option, les jeux qui testent l’ID `$21` voient une cartouche compatible Saturnus, mais leurs sauvegardes par `BUP_*` device 1 échouent (renvoient 8) et sont perdues à la fermeture.
- **CORRECTION** : aucune (option explicite hors doc) ; tester l’ID/format déjà couverts. 
- **RISQUE** : nul.

**CART-01b — La cartouche de sauvegarde CS1 n'est ni intégrée à `BUP_*` (device 1) ni persistée en NVRAM**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_hle_bup.c:223` : `if (c->r[4] != 0) return 0;` puis `l.288-291` `c->r[0] = 8` pour device 1 ; `saturn_bus.c:197-212` ne référence `backup_ram` que dans `backup_read`; `saturn_nvram.c:78-86` ne l’écrit pas.
- **PREUVE DOC** : ST-162-R1 p. 44 : `BUP_SelPart`/`BUP_Format`/`BUP_Stat` acceptent « device 1: memory cartridge or parallel interface » ; p. 39 : la bibliothèque doit servir les devices de sauvegarde.
- **IMPACT** : faible (uniquement quand `DEEPEEL_SAT_CART=backup` ; les jeux qui utilisent `BUP_*` device 1 échouent et les sauvegardes cartouche sont perdues à la fermeture) ; sans option, console nue sans cartouche, comportement attendu.
- **CORRECTION** : implémenter device 1 dans `saturn_hle_bup.c` en réutilisant les primitives de blocs sur `backup_ram`, avec détection de l’option ; effort M. Test : `BUP_SelPart(1,0)`/`BUP_Stat(1)` avec et sans cartouche ; écriture/lecture croisées avec `saturn_bus`.
- **RISQUE** : faible ; comme CART-01a/BUP-02a, n’affecte pas le défaut sans option.

**CART-02a — Extended RAM Cartridge : pas de mode 8 Mbit (ID `$5Ah`), seulement 32 Mbit (`$5Ch`)**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn.h:13-14` : `#define SATURN_CART_RAM_BASE 0x02400000u`, `SATURN_CART_RAM_SIZE 0x400000u` ; `saturn_bus.c:62` mappe 64 pages (4 Mio) en continu ; `saturn_bus.c:251` : `if (s->cart_ram_enabled && saturn_physical(addr) == 0x04ffffffu) return 0x5c;` ; aucun autre ID, aucune taille 1 Mio.
- **PREUVE DOC** : ST-TECH-47 §1 : « mounted with the 8 Mbit portion (configuration : 4 Mbit x 2 […]» ; §3 Table 1 : carte 8 Mbit = DRAM0 `22400000h-2247FFFFh` et DRAM1 `22600000h-2267FFFFh` (1 Mio utile), carte 32 Mbit = `22400000h-227FFFFFh` (4 Mio) ; §5 Table 2 : « 8Mbit : 5Ah ; 32Mbit : 5Ch (Reserved) » ; §9 étape 1 : « Verify the cartridge ID. (in the case of 8Mbit, this is "5Ah") ». (Note : ST-TECH-47 donne 5Ah pour 8Mbit et 5Ch réservé pour 32Mbit ; le code n’offre que 32Mbit/5Ch.)
- **IMPACT** : faible/moyen. Les cartouches 4 Mio (32 Mbit, les plus courantes sur Saturn, ex. jeux de combat/shmup) fonctionnent ; une cartouche 1 Mio (8 Mbit) ou un jeu qui teste `ID==5Ah` échoue ou ne détecte pas la cartouche ; le code retournant toujours `5Ch` ne peut pas satisfaire un jeu qui exige 5Ah. (La plupart des jeux testent `5Ah || 5Ch` selon ST-TECH-47 §9, donc impact souvent limité.)
- **CORRECTION** : ajouter une option/configuration 8 Mbit (taille 1 Mio et ID `5Ah`, miroir ou mapping DRAM0/DRAM1 avec trou `$22480000-$225FFFFF`) en plus du 32 Mbit ; effort M (mapping + option CLI/env). Test : mode 8 Mbit, lire `$24FFFFFF` = `5Ah`, écrire/lire DRAM0 et DRAM1, vérifier que `$22500000` n’est pas aliasé ; mode 32 Mbit ID `5Ch`.
- **RISQUE** : faible ; nouveau mode optionnel, ne change pas le 4 Mio par défaut ; si le jeu écrit dans le trou, comportement à définir.

**CART-02b — Pas de vérification de l'écriture d'initialisation à `$257EFFFE`**  
- **VERDICT : SANS OBJET** (résultat indéfini selon ST-TECH-47 si autre que 1 ; l’écriture correcte à 1 est acceptée par le code, impact nul pour logiciel conforme)
- **PREUVE CODE** : `saturn_bus.c:251` répond `5Ch` à `$04FFFFFF` ; aucune trace de `$257EFFFE` ni de drapeau d’initialisation dans `saturn_bus.c`/`sh2.c` (recherche `257E`, `257e` : rien) ; les écritures dans `cart_ram` sont acceptées directement (`saturn_bus.c:76, 419-425`).
- **PREUVE DOC** : ST-TECH-47 §4 : « Initialization — Write "1" to the address: 257EFFFEh (W/O) […]» §9 étape 3 : « Write "1" in word size on the initialization address 257EFF […]»
- **IMPACT** : nul pour les jeux conformes (qui écrivent 1) ; un jeu/outil qui écrirait autre chose verrait une carte fonctionner quand le matériel donnerait un résultat indéfini.
- **CORRECTION** : mémoriser le write `$257EFFFE` (mot) et n’activer la cartouche qu’après un `1` (ou au moins journaliser/test) ; effort S. Dépendance : définir le comportement si écriture autre (ST-TECH-47 dit indéfini, donc ne pas inventer). Test : écrire 1 → accès OK ; ne rien écrire → selon modèle choisi (accès ou non).
- **RISQUE** : faible ; si des jeux accèdent à la carte sans l’init (par erreur), ils cesseraient de fonctionner ; laisser l’accès permissif est plus sûr pour l’émulation.

**CART-02c — Registres A-bus ASR0/AREF non appliqués ; vitesse carte ≈ WRAM au lieu de ~4×**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `sh2.c:619-622` : `wram_access_cost` ne distingue que `wram_is_low` (14/7) et `rom_or_backup` (16/8, plage `<0x00100000` ou `$180000-$1FFFFF`), sinon `7` ; `$02400000` tombe donc dans `return 7u;` comme la WRAM haute (`l.629-632`), et une lecture 32 bits coûte 7 (ou ligne de cache) au lieu de ~4× ; aucun des registres `SCU+0xb0` (ASR0) / `SCU+0x33` (AREF) n’est lu par `sh2.c`/`saturn_bus.c` (recherche `ASR`, `AREF`, `0x1ff01ff0`, `0x13301ff0` : seuls les HLE boot écrivent `0x1ff01ff0` en initialisation `saturn_hle_sys.c:69-70` et `saturn_hle_devices.c:33-34`, sans usage ultérieur).
- **PREUVE DOC** : ST-TECH-47 §7 : « Access Speed — It will take approximately four times the am […]» §8 : « A-Bus set register (25FE0080h) = 2330 1FF0h … A-Bus refresh […]», avec précharge/weights ; ST-097 §3.3-3.5 (A-bus ASR0/AREF) décrit les temps d’accès programmables.
- **IMPACT** : moyen pour les jeux utilisant la RAM cart pour du streaming/code/data : le CPU SH-2 accède ~4× plus vite que sur console, ce qui décale les boucles de timing et peut créer des conditions de course (ou l’inverse) ; les jeux qui ne mesurent pas le temps ne voient rien.
- **CORRECTION** : dans `sh2.c:wram_access_cost` / `bus_occupy`, appliquer un coût A-bus CS1 (≈4×7 = 28 bus clocks par transfert 16 bits, 56 par long, ou selon `ASR0`/`AREF`) pour `$02400000-$027FFFFF` ; lire réellement `SCU+0xb0` et `SCU+0x33` pour les cycles programmés ; effort M (table A-bus générique). Test : mesure cycles lecture 16/32 bits dans la cartouche vs WRAM ; vérifier ~28/56 et l’effet de ASR0/AREF.
- **RISQUE** : moyen ; ralentir la carte peut casser des jeux qui comptent sur la vitesse actuelle (probablement plus proche du matériel mais TAS/sync changent) ; option de profil conseillée.

**CART-02d — Restrictions DMA/burst de la RAM cart : « écritures SCU DMA acceptées »**  
- **VERDICT : RÉFUTÉ** (le point précis « écritures SCU DMA acceptées » est faux : elles sont rejetées ; l’absence de lecture SCU DMA est un défaut distinct, voir CART-02d2)
- **PREUVE CODE** : `saturn_devices.c:298-308` `dma_destination` n’inclut PAS `SATURN_CART_RAM_BASE` (`0x02400000`) ; `dma_burst` `l.350-360` teste `dma_destination` et renvoie `-1` si destination non supportée → `dma()` `l.442-444` `unsupported: state.dma_unsupported++; raise_irq(s, 12);`. Donc une écriture SCU DMA vers la cartouche est **rejetée** (IRQ DMA illégale), pas acceptée. En revanche une **lecture** SCU DMA depuis la cartouche (`src=$02400000`, `dst=WRAM`) est elle aussi rejetée par `dma_burst` (`dma_b_bus_source` ne contient pas la carte, et `saturn_peek` lit la carte mais le test d’acceptation `l.357` refuse la source non WRAM/B-bus), alors que ST-TECH-47 §7 l’autorise. Pour les écritures SH-2 DMAC/normales dans la carte : aucun contrôle de « burstwrite » n’est fait (les écritures SH-2 ou DMAC passent par `write_bus` générique).
- **PREUVE DOC** : ST-TECH-47 §7 : « Read-out from Extended RAM Cartridge — From normal access, […]»
- **IMPACT** : moyen/faible. Les lectures CPU de la carte fonctionnent ; un jeu qui utilisait le SCU DMA pour lire la RAM cart (autorisé) reçoit une IRQ DMA illégale/n’obtient rien ; une écriture SCU DMA (interdite) est correctement refusée (bonus). Le « burstwrite » interdit n’est pas distingué (l’écriture DMAC en mode burst est acceptée comme normale).
- **CORRECTION** : ajouter `range_contains(addr, width, SATURN_CART_RAM_BASE, SATURN_CART_RAM_SIZE)` aux sources acceptées de `dma_b_bus_source`/`dma_burst` (lecture SCU DMA), et conserver l’interdiction en destination (`dma_destination`) ; pour le burst, distinguer dans le DMAC SH-2 l’écriture burst vers la carte (ou au moins documenter) ; effort M. Test : SCU DMA cart→WRAM réussit et IRQ de fin normale ; SCU DMA WRAM→cart échoue (IRQ 12) ; vérifier le mode burst DMAC.
- **RISQUE** : faible/moyen ; autoriser SCU DMA lecture change les transferts de certains jeux (fidélité accrue) ; TAS si un jeu utilisait l’IRQ d’échec comme sentinelle (peu probable).

**CART-02d2 — Lectures SCU DMA depuis la RAM cart non supportées (autorisées par ST-TECH-47 §7)**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_devices.c:298-319` : ni `dma_destination` ni `dma_b_bus_source` n’incluent `SATURN_CART_RAM_BASE` (`0x02400000`) ; `dma_burst` `l.350-360` : `if ((!port && !in_wram(from, width) && !dma_b_bus_source(from, width)) || !dma_destination(dst, width)) return -1;` → pour une source cartouche et destination WRAM, `in_wram(from)` false, `dma_b_bus_source(from)` false → `-1` ; `dma()` `l.442-444` incrémente `dma_unsupported` et lève l’IRQ 12.
- **PREUVE DOC** : ST-TECH-47 §7 : « Read-out from Extended RAM Cartridge … As for DMA, you can […]» (écriture : SH2 seulement).
- **IMPACT** : faible/moyen. Un jeu qui transfère la RAM cart vers la WRAM par SCU DMA (chargement de données/streaming) échoue et reçoit l’IRQ d’erreur DMA ; ceux qui lisent par le SH-2 normal ne voient rien.
- **CORRECTION** : accepter `SATURN_CART_RAM_BASE` dans `dma_b_bus_source`/`dma_burst` pour les lectures SCU DMA (source seulement), avec coût A-bus CS1 ; effort M (voir CART-02c). Test : SCU DMA `$02400000 → WRAM` produit les bons octets et IRQ 11/10 de fin ; SCU DMA `WRAM → $02400000` continue d’échouer (IRQ 12).
- **RISQUE** : faible/moyen ; les jeux qui utilisent le SCU DMA cart obtiennent désormais un vrai transfert (TAS/chargements plus fidèles) ; risque de régression si un jeu comptait sur l’échec (rare).

**CART-02e — Division DRAM0/DRAM1 non distincte**  
- **VERDICT : SANS OBJET** (en mode 32 Mbit l’adressage continu `22400000-227FFFFF` est identique à Table 1 ; le mode 8 Mbit est traité en CART-02a)
- **PREUVE CODE** : `saturn_bus.c:42,62,76` mappe `R_CART` sur 4 Mio continus ; aucune séparation de banques.
- **PREUVE DOC** : ST-TECH-47 §3 Table 1 : 32 Mbit = `22400000h-227FFFFFh` (DRAM0 en haut, DRAM1 `22600000h-227FFFFFh`), 8 Mbit = DRAM0 `22400000h-2247FFFFh` et DRAM1 `22600000h-2267FFFFh`. Pour 32 Mbit l’espace est continu de `22400000` à `227FFFFF`, donc l’absence de division n’est pas observable ; pour 8 Mbit elle l’est (trou + miroirs).
- **IMPACT** : nul en 32 Mbit ; inclus dans l’impact de CART-02a en 8 Mbit.
- **CORRECTION** : aucune pour 32 Mbit ; implémenter le mapping 8 Mbit avec la division dans CART-02a. Test : adresses du trou en 8 Mbit vs continuité en 32 Mbit.
- **RISQUE** : nul en 32 Mbit.

**CART-03a — Cartouche de données ROM CS0 (`$02000000`/cache `$22000000`) absente : pas de chargement, ID, checksum, ni code périphérique `W`/`R`**  
- **VERDICT : CONFIRMÉ** (absence de la cartouche ROM CS0 ; l’affirmation sur le code périphérique `W` est traitée en CART-03b)
- **PREUVE CODE** : `saturn_bus.c:60-66` `bus_page` ne mappe aucune page CS0 ROM ; `saturn_bus.c:254` : `return a - 0x02000000u < 0x03000000u || a - 0x05800000u < 0x00100000u ? 0xff : 0;` (sans cartouche, `$02000000-$04FFFFFF` répond `$FF`) ; aucun chargement d’image cartouche dans `saturn_image.c`/`saturn_hle_boot.c` (seuls WRAM/ISO/cart_ram 4Mio) ; `saturn_hle_cd.c:339-341` ne vérifie que la zone, pas le champ compatible peripheral `$50-$5F`.
- **PREUVE DOC** : ST-TECH-46 §1-6 : « This data cartridge is a ROM cartridge for data that uses t […]» ; ST-097 §1.2 p. 4 : CS0 `$02000000` 32 Mio. ST-TECH-47 §6 : « Describe Include "W" in SYSTEM ID's "Corresponding peripheral (start address: 50Hh)" » (règle pour l’auteur du disque utilisant une RAM cart) ; ST-TECH-46 §1.3 : « The peripheral that corresponds to the SYSTEM ID of the CD-ROM has an "R" added » (règle d’édition, pas une fonction de la Boot ROM). ST-079B p. 6-8 décrit le contrôle du boot code/zone mais pas le rejet selon `R`/`W`.
- **IMPACT** : moyen/faible pour CS0 (jeux/extension sur cartouche données, peu nombreux, ne démarrent pas ou lisent `$FF` ; le code périphérique `W`/`R` n’est pas une vérification de la console, donc l’ignorer n’a pas d’effet pour les jeux valides). 
- **CORRECTION** : pour CS0 : ajouter une option de chargement de ROM cartouche (fichier + mapping `$02000000-$03FFFFFF`, alias cache `$22000000`), exposer l’ID/checksum tels quels (la vérification est faite par le jeu, pas par l’émulateur), et appliquer le temps d’accès A-bus CS0 (`ASR0`) ; effort L. Pour `W`/`R` : aucune vérification dans le HLE (ce n’est pas documenté comme test du boot ROM) ; si un jeu vérifie lui-même l’en-tête du disque, il lit le disque. Test : charger une cartouche ROM de test, lire l’ID à `$22000000`, vérifier le checksum côté jeu ; vérifier `$02000000` = `$FF` sans cartouche.
- **RISQUE** : moyen ; ajouter une cartouche ROM change la carte mémoire et les tests `saturn_bus`/`saturn_native` ; laisser désactivée par défaut.

**CART-03b — « Code périphérique `W` dans l'ID système du disque non vérifié par le HLE »**  
- **VERDICT : RÉFUTÉ** (règle d’édition du disque, pas comportement documenté de la Boot ROM/du HLE)
- **PREUVE CODE** : `saturn_hle_cd.c:339-341` : seul le caractère de zone dans `$40-$49` est testé ; aucun test des octets `$50-$5F` (compatible peripheral) ; `saturn_hle_sys.c:36-53` ne fait que déterminer le code région.
- **PREUVE DOC** : ST-TECH-47 §6 : « Corresponding Peripheral-Character Code — Describe Include […]» ; ST-TECH-46 §1.3 : « The peripheral that corresponds to the SYSTEM ID of the CD-ROM has an "R" added » : ce sont des consignes aux éditeurs pour que le *jeu* (ou le contrôle de disque) sache qu’une cartouche est requise. ST-079B-R3 p. 6-8 ne documente pas de rejet de la Boot ROM sur `R`/`W` ; ST-040 §4.2 décrit le champ « Compatible Peripheral (Start address: 50H) — Enter informat […]» (périphériques d’entrée, pas cartouche).
- **IMPACT** : nul pour les jeux valides ; un jeu qui exige une cartouche lit lui-même l’en-tête du disque et l’ID de la cartouche (absent → il affiche son message d’erreur), pas la peine que le HLE rejette le disque.
- **CORRECTION** : aucune ; ne pas ajouter de rejet `W`/`R` côté HLE (cela rejetterait des disques valides sur console nue). Test : un disque avec `W`/`R` ou sans se lance de la même façon en HLE (comme sur console sans cartouche, le jeu gère).
- **RISQUE** : nul.

---
## Section 12 — Horloges et vidéo NTSC/PAL

### 12.1 Horloges et base de temps

**12-01a — Fréquence maître NTSC : l'audit annonce « 28,6364 exact, 26,85 au lieu de 26,8741 (−0,1 %) » ; chiffres et conclusion faux**  
- **VERDICT : CONFIRMÉ pour un léger écart NTSC, mais les valeurs de l’audit sont fausses (écart réel ≈ +0,29 % sur les deux modes à 60 Hz, pas −0,1 % ; le ratio son est exact)**
- **PREUVE CODE** : `saturn_devices.c:12-15` : `return ((s->state.vdp2_regs[1] & 1u) ? 455u : 427u) * 4u;` ; `l.30-33` : `saturn_frame_lines` 263/313, `second_cycles = 60 * frame_cycles` (NTSC) ; en 320 points : `263 * 1708 * 60 = 26 952 240` cycles/s, en 352 points `263 * 1820 * 60 = 28 719 600` cycles/s. `m68k.c:352-357` : `sound_clock_ratio` renvoie `394240` (352) ou `420092` (320) ; `11289600/0.420092 = 26.874113 MHz`, `11289600/0.394240 = 28.636364 MHz` (le commentaire `l.353` « 26.84659 » est une coquille sans effet).
- **PREUVE DOC** : ST-169-R1 p. 3 : « The PLL oscillation frequency is in the 320 mode (NTSC: 26. […]» ; ST-013-R3 p. 37 : VDP CLK NTSC 26,8426 MHz (320/640) et 28,6364 MHz (352/704), PAL 26,6564 / 28,4375 MHz. ST-077-R2 p. 10 : MC68EC000 à 11,2896 MHz.
- **IMPACT** : faible. Les jeux synchronisés sur VBlank comptent en trames : pas de dérive perceptible ; les compteurs en cycles absolus (RTC `second_cycles`, timers CD, comparaisons de temps) sont ~0,29 % plus rapides que les fréquences ST-169, et ~0,41 % vs ST-013 en 26,8426 (le son suit le ratio 26,8741 : relatif image/son, ~0,29 % aussi). 
- **CORRECTION** : si l’on veut coller aux fréquences absolues ST-169, il faudrait ~1703,4 cycles/ligne en 320/640 et ~1814,4 en 352/704 à 60 Hz (ou considérer que la fréquence de trame réelle est 59,826 Hz et non 60, ce qui redonne 1708/1820 exacts) ; ce choix affecte tout le timing/TAS. Effort M-L ; dépendance : décider si le \"cycle maître\" du modèle est 1/26,95224 MHz (frame-locked 60 Hz) ou 1/26,8741 MHz (horloge réelle). Test : calculer la fréquence dérivée (frame_cycles × 60) et comparer à ST-169 ; mesurer le temps de 60 trames.
- **RISQUE** : élevé sur TAS/sync si on change les cycles par trame ; documenter d’abord l’hypothèse (frame-locked vs horloge) sans modifier.

**12-01b — PAL non ralentie : mêmes 1708/1820 cycles par ligne qu’en NTSC, pas de distinction 26,6875/28,4375 MHz**  
- **VERDICT : CONFIRMÉ** (l’écart structurel est réel) — mais la magnitude de l’audit (« ~0,7 % trop rapide ») est fausse/ambiguë
- **PREUVE CODE** : `saturn_devices.c:12-15` ne regarde pas `saturn_is_pal` ; `l.30-33` change seulement 263→313 lignes et 60→50 trames ; `saturn_m68k.c:354-357` garde les ratios NTSC `394240/420092` en PAL. Fréquence implicite à 50 Hz : 320/640 = `313*1708*50 = 26 730 200` Hz (vs ST-169 26,6875 MHz → +0,16 %) ; 352/704 = `313*1820*50 = 28 483 000` Hz (vs 28,4375 MHz → +0,16 %). Le ratio son restant 0,420092, le 68000 tourne à `26 730 200×0,420092 = 11,2291 MHz` au lieu de 11,2896 MHz (−0,54 % par rapport au son réel PAL), soit ~0,7 % sous le ratio PAL correct (11,2896/26,6875 = 0,4230295 vs 0,420092).
- **PREUVE DOC** : ST-169-R1 p. 3 (fréquences PAL citées en 12-01a) ; ST-013-R3 p. 37 : VDP CLK PAL 26,6564 MHz (320/640), 28,4375 MHz (352/704) ; ST-058-R2 §2.3 p. 15-16 : 313 lignes PAL. ST-077-R2 p. 10 : 68EC000 11,2896 MHz (sans distinction PAL).
- **IMPACT** : moyen/faible. Les jeux PAL voient 50 VBlank/s, la bonne résolution et le bit PAL ; mais les timers/CD/son par rapport au temps réel et les ratios image-son dérivent de ~0,16 à ~0,7 % ; les jeux qui mesurent des durées réelles (musique, séquences temporelles) peuvent dériver lentement.
- **CORRECTION** : paramétrer les cycles/ligne et/ou le ratio son en PAL (26,6875/28,4375 MHz, ratio 0,4230295 pour 320 PAL et 0,3969969 pour 352 PAL) ; effort L (impacte `saturn_line_cycles`, `second_cycles`, `sound_clock_ratio`, `saturn_cd` qui a déjà `cd_clocks` avec diviseurs 65/61 NTSC !). Dépendance : vérifier le diviseur CD PAL (CD clock 11,2896 fixe ?). Test : `saturn_is_pal`, 313 lignes, 50 Hz, ratio son, comparer aux fréquences ST-169.
- **RISQUE** : élevé sur les films/TAS PAL et la synchronisation vidéo PAL ; le modèle NTSC ne doit pas changer.

**12-01c — Affirmation « 640 (010, bit0=0) reste à 1708 cycles alors que ST-013 le place à 28,6364 MHz »**  
- **VERDICT : RÉFUTÉ** (erreur de lecture de la table ST-013 ; le code est conforme)
- **PREUVE CODE** : `saturn_devices.c:14` : `return ((s->state.vdp2_regs[1] & 1u) ? 455u : 427u) * 4u;` ; `vdp2_regs[1]` est l’octet bas de TVMD (`saturn.h`/`saturn_vdp.c` `reg(s,0x00)`), bit0 = HRESO0. HRESO 00 (320) et 10 (640) ont bit0=0 → 427×4=1708 ; HRESO 01 (352) et 11 (704) bit0=1 → 455×4=1820. `saturn_vdp.c:1506-1508` : `xs = (tvmd & 2) ? 2 : 1; width = ((tvmd & 1) ? 352 : 320) * xs;` donne 320/352/640/704 (pas de confusion de bits).
- **PREUVE DOC** : ST-013-R3 p. 37, tableau des modes VDP1, colonnes « Resolution » et « VDP CLK (MHz) » : lignes dans l’ordre 320x224/320x240 (26,8426/26,6564), 352x224/352x240 (28,6364/28,4375), 640x224/640x240 (26,8426/26,6564), 704x224/704x240 (28,6364/28,4375) ; ST-169 p. 3 : « 320 mode » vs « 352 mode » ; ST-058-R2 p. 18 : tableau HRESO 000/001/010/011 = 320/352/640/704. Donc 640 partage bien l’horloge basse de 320, 704 celle de 352.
- **IMPACT** : nul (le code est juste) ; l’audit aurait induit une \"correction\" erronée.
- **CORRECTION** : aucune ; retirer l’affirmation de l’audit (§12.1, §12.4, §14.1). Test : `saturn_hblank` avec HRESO=010 → 1708 cycles/ligne, HRESO=011 → 1820, HCNT/HBLANK cohérents.
- **RISQUE** : nul.

**12-01d — Valeurs 427/455 points et bordures : origine Saturnus, non vérifiables dans ST-058/ST-013**  
- **VERDICT : SANS OBJET** (valeurs d’oracle Saturnus, la doc ne donne pas ces totaux de points/ligne)
- **PREUVE CODE** : `saturn_devices.c:9-11` commentaire : « dots: 427 in 320/352-dot mode and 455 in 640/704-dot mode (Saturnus vdp2.cpp HTimings) » (le commentaire écrit 320/352 et 640/704, ce qui est inversé par rapport au code `bit0=1` : 352/704 à 455 ; c’est une coquille de commentaire) ; `l.14` ; `vblank_line` `l.40-49` cite « Saturnus VTimings » ; `out_lines` `l.838-840` cite « Saturnus VTimings ».
- **PREUVE DOC** : ST-058-R2 §2.1-2.5 p. 12-23 donne les résolutions (320/352/640/704 × 224/240/256), 263/313 lignes, et les bits TVSTAT/HCNT/VCNT/CRAO, mais pas les nombres exacts 427/455 points par ligne ni les lignes de bordure (233/241/257/265/273/32/24/16). ST-013 p. 120-140 donne des tableaux de périodes VDP mais pas ces totaux de points sous cette forme.
- **IMPACT** : faible pour les jeux (synchronisation VBlank/HBlank correcte sur les observations NiGHTS) ; peut différer de quelques cycles/lignes sur du hardware non mesuré.
- **CORRECTION** : corriger le commentaire `320/352` ↔ `352/704` ; si une table ST-058/ST-013 de nombre de points par ligne existe ailleurs, l’ajouter au dossier et comparer. Aucun changement de code sans référence. Effort S (commentaire).
- **RISQUE** : modifier 427/455 ou les bordures casserait la synchronisation TAS (constantes Saturnus) ; ne pas toucher.

### 12.2 Lignes, VBlank, HBlank et statuts

**12-02a — ODD (TVSTAT bit 1) figé à 1, pas de bascule de champ en entrelacement**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_devices.c:74-81` `beam_write` : `const uint8_t tv = (uint8_t)((s->state.vdp2_regs[5] & ~1u) | (unsigned)saturn_is_pal(s));` puis `vdp2reg_set(s, 5, dot >= active_dots ? (tv | 6u) : ((tv & ~4u) | 2u));` : le bit 1 (`ODD`) est toujours forcé à 1 dans les deux branches (`|6u` = bits 2 et 1 ; `|2u` = bit 1) ; jamais 0. Aucun état de champ dans `SaturnState`.
- **PREUVE DOC** : ST-058-R2 p. 22 : « Scan Field Flag : Odd/even field flag (ODD), bit 1 — Scan c […]» ; p. 14 §2.2 : « The single-density interlace mode is 2 fields (1/30 sec.) p […]»
- **IMPACT** : moyen/faible. Les jeux qui lisent ODD pour distinguer les champs (rendu entrelacé, effets de flicker, test 240p suite cité dans le commentaire code) voient toujours « odd » ; les jeux non entrelacés ne voient pas de différence (ODD=1 conforme).
- **CORRECTION** : maintenir un compteur de champ/trame dans `SaturnState` basculant à chaque trame (ou champ pour LSMD=10/11) et écrire ODD=champ&1 dans `beam_write`, en gardant 1 en non-entrelacé ; effort S-M. Dépendance : timing exact des champs (2 champs par trame 1/30 s en entrelacé ; le modèle a une trame = 1 champ ? voir LSMD). Test : LSMD=11, lire TVSTAT sur deux trames → bit1 alterne ; LSMD=00 → 1.
- **RISQUE** : moyen ; les jeux qui supposent ODD=1 en entrelacé (ou les TAS vidéo) changent ; synchroniser avec 12-04d.

**12-02b — EXLTFG et EXSYFG absents**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_devices.c:74-81` ne pose dans TVSTAT que les bits 0 (PAL), 1 (ODD), 2 (HBLANK), 3 (VBLANK) ; les bits 8 (EXSYFG) et 9 (EXLTFG) ne sont jamais écrits ; les registres EXLTEN/EXSYEN (`SATURN_VDP2_REGS + 0x02/0x04`) ne sont pas exploités dans `saturn_devices.c` (recherche `EXLT`, `EXSY` : rien).
- **PREUVE DOC** : ST-058-R2 p. 22 : « External latch flag (EXLTFG), bit 9 — Through external sign […]» ; « External SYNC flag (EXSYFG), bit 8 — Displays whether the i […]» ; p. 267 (bit map) : EXLTEN `$180002` bit 9, EXSYEN bit 8 ; p. 20-21 : latch via external signal / external sync.
- **IMPACT** : faible. Peu de jeux utilisent le latch externe ou la synchronisation externe (outils de dev, video capture) ; un jeu qui active EXLTEN et lit EXLTFG restera à 0, et EXSYFG à 0.
- **CORRECTION** : stocker les bits EXLTEN/EXSYEN, implémenter le latch HV→HCNT/VCNT sur front externe (ou au moins lever EXLTFG à l’écriture/lecture selon modèle) et EXSYFG quand la synchro externe est active ; bits effacés à la lecture de TVSTAT ; effort M. Dépendance : source de signal externe (SMPC PAD/VDP2 latch) à définir. Test : activer EXLTEN, écrire un front simulé, lire TVSTAT bit9=1 puis 0 à la relecture ; EXSYEN → EXSYFG.
- **RISQUE** : faible ; ajouter la logique de latch peut modifier les lectures TVSTAT des jeux qui lisent déjà bits8/9 (actuellement 0) ; TAS si un jeu les teste.

**12-02c — « HCNT plafonné à 320/352 points sans distinction 640/704 »**  
- **VERDICT : RÉFUTÉ**
- **PREUVE CODE** : `saturn_devices.c:68-73` `beam_write` : `const uint32_t dot = pos >> 2; vdp2reg_set(s, 0x0a, line>>8); vdp2reg_set(s, 0x0b, line); vdp2reg_set(s, 0x08, dot>>8); vdp2reg_set(s, 0x09, dot);` : HCNT = `pos>>2`, soit 0..426 (427 points) ou 0..454 (455 points) selon le mode, il **n’est pas plafonné** à 320/352. `active_dots` (`l.77`) ne sert qu’au seuil du bit HBLANK de TVSTAT : `const uint32_t active_dots = (s->state.vdp2_regs[1] & 1u) ? 352u : 320u;` — en 640/704, les points physiques sont 2× les points de 4 cycles (640 pixels = 320 unités de 4 cycles, 704 = 352), donc le seuil 320/352 est correct pour HBLANK.
- **PREUVE DOC** : ST-058-R2 p. 23 : « The H counter register shows the H counter value… For norma […]» (HCNT compte en unités de 2 points / 4 cycles) ; p. 21-22 TVSTAT HBLANK.
- **IMPACT** : nul ; le code est conforme. 
- **CORRECTION** : aucune ; corriger l’affirmation de l’audit. Test : en HRESO=010 (640), lire HCNT en fin de ligne visible et vérifier qu’il atteint ~320 puis monte pendant le blanking (426) ; HBLANK bascule à 320.
- **RISQUE** : nul.

**12-02d — « Ligne VBlank pour 256 lignes NTSC non pertinente (mode PAL) »**  
- **VERDICT : SANS OBJET**
- **PREUVE CODE** : `saturn_devices.c:35-39` `active_lines` retourne 256 pour VRESO=10 ; `l.45-49` `vblank_line` NTSC `(vres & 1) ? 241 : 233` → 233 pour VRESO=10 ; PAL 273. Le mode VRESO=10 n’est autorisé qu’en PAL.
- **PREUVE DOC** : ST-058-R2 p. 17 : VRESO 00=224 lignes (NTSC/PAL), 01=240 (NTSC/PAL), 10=256 « PAL format TV », 11 non autorisé. ST-013 p. 14-16 : résolutions 256 PAL.
- **IMPACT** : nul (un disque NTSC ne devrait pas écrire VRESO=10 ; s’il le fait, le comportement est hors spec).
- **CORRECTION** : aucune (éventuellement forcer/ignorer VRESO=10 en NTSC). Test : vérifier qu’en NTSC VRESO=10 n’arrive pas sur disques valides.
- **RISQUE** : nul.

**12-02e — Option `SATURN_HBLANK_EVERY_LINE` (HBlank sur les 263 lignes)**  
- **VERDICT : SANS OBJET** (option d’expérimentation désactivée par défaut, pas un écart à la doc)
- **PREUVE CODE** : `saturn_devices.c:51-57` : commentaire « Experimental: raise SCU source 2 on every line… Tried for a […]» ; `#ifndef SATURN_HBLANK_EVERY_LINE #define 0` ; `l.775-789` : `#if SATURN_HBLANK_EVERY_LINE` boucle jusqu’à `last_line` sinon jusqu’à `last_line && line <= active_lines(s)`.
- **PREUVE DOC** : ST-097 §2.2 p. 29-33 : HBlank source 2 ; ST-058 p. 15-16 décrit HBlank sur chaque ligne visible, pas sur les lignes de VBlank ; aucune option de ce type.
- **IMPACT** : nul en fonctionnement normal (désactivée) ; si activée par env, ajoute des IRQ HBlank sur les bordures (hors doc).
- **CORRECTION** : aucune ; conserver comme option de debug documentée. Test : défaut → exactement 224 IRQ HBlank/trame en 224 lignes (`saturn_hblank`), option → 263.
- **RISQUE** : nul par défaut.

**12-02f — Bordures exactes en double densité/PAL reprises de Saturnus, non vérifiables ligne à ligne sans tableau ST-058 complet**  
- **VERDICT : INCERTAIN** (non vérifiable dans les manuels fournis, valeurs Saturnus)
- **PREUVE CODE** : `saturn_devices.c:40-49` (vblank_line « Saturnus VTimings: bottom blanking begin + 1 »), `l.833-846` (out_lines NTSC 8, PAL 32/24/16 « Saturnus VTimings ») ; échange à `(out_lines + 1) * line` (`l.845-849`).
- **PREUVE DOC** : ST-058-R2 §2.3 p. 15-16 décrit la structure trame (intervalles actif/VBlank/HBlank) et les résolutions, sans tableau numérique de lignes de bordure pour NTSC/PAL ; ST-013 p. 14-16 donne les résolutions mais pas les lignes de bordure. Les valeurs sont donc des observations Saturnus, cohérentes avec le test `saturn_hblank` (233/241, VCNT/HCNT) mais non confrontables à une phrase du manuel.
- **IMPACT** : faible ; risque de décalage de quelques lignes/cycles sur des jeux sensibles aux bordures (effets raster, split screen) par rapport au matériel non mesuré.
- **CORRECTION** : aucune sans document/table ; ajouter le tableau ST-058 s’il existe dans une autre édition, comparer. Test : déjà `saturn_hblank`.
- **RISQUE** : modifier les bordures casse la synchronisation TAS/Saturnus ; ne pas toucher.

### 12.3 Changement d'horloge et cadence PAL

**12-03a — Durée de CKCHG/SYS_CHGSYSCK : ~50 ms (3 VBlank) au lieu de 100-110 ms**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_devices.c:1171-1184` : `s->state.smpc_done = s->state.cycles + (frame - phase) + (phase < active ? 2u : 3u) * frame;` (3 VBlank-In) ; `saturn_hle_sys.c:83-99` attend 3 trames si `SATURN_CLOCK_WAIT`, sinon ~600 cycles (`l.110-114`).
- **PREUVE DOC** : ST-169-R1 p. 30-31 (CKCHG352/CKCHG320) : « Execution Time … 100 msec + α » ; ST-162-R1 p. 3 : « The clock change process time is about 110 ms, which includ […]»
- **IMPACT** : moyen. Écart de 50 à 60 ms sur la bascule ; jeux qui mesurent la durée ou attendent des resets voient une différence ; la résolution et le NMI arrivent au bon moment relatif aux trames.
- **CORRECTION** : même que HLE-02a : viser ≥100 ms (ou documenter le choix Saturnus/TAS) ; effort L. Test : mesurer `smpc_done - cycles` et trames pour CKCHG, comparer 100 ms/110 ms.
- **RISQUE** : élevé sur TAS Saturnus (3 VBlank) et la synchro vidéo ; option nécessaire.

**12-03b — Reset partiel incomplet : pas de standby maître/WDT, pas de reset FRT/SCI**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_devices.c:1160-1184` : seul `slave_on=0`, `saturn_snd_command(s,0)`, `memset(vdp2_regs+0x00/+0x0e/+0x20)`, `sh->irq_pending=0`, `scu_isource=0`, `poke32(SCU_IMS,0xbfff)`, `video_phase %= line`, puis `smpc_done` ; aucune écriture dans `sh2[0].onchip` (FRT/SCI) ni `sh2[0].cpu.stop=standby` ; `saturn_smpc_set_clock` (`l.630-635`) ne touche que `dot352` et le CD.
- **PREUVE DOC** : ST-162-R1 p. 3 : « * Note Because master SH is in the standby mode during cloc […]» ; ST-169 p. 30-31 : « Master SH-2: Return from boot ROM clock change routine » et « Slave SH-2: OFF ».
- **IMPACT** : moyen. Les timers FRT/SCI du maître gardent leur état/configuration au lieu d’être réinitialisés ; un jeu qui utilise FRT/SCI après bascule dans l’hypothèse d’un reset (compteurs à zéro, interruptions désactivées) peut avoir des IRQ inattendues/timings faux.
- **CORRECTION** : dans le reset de bascule (`saturn_devices.c:1160+`), remettre `sh2[0].onchip[0x10..0x1f]` (FRT) et `[0x18..]` SCI à leurs valeurs reset, arrêter/réarmer FRT ; simuler le standby (ou au moins les états) ; effort L. Test : armer FRT/SCI, basculer, vérifier FTCSR/TIER/SCR remis aux valeurs reset (ST-169/ST-162) ; plus d’IRQ parasitaires.
- **RISQUE** : moyen ; les jeux qui ne réinitialisaient pas FRT/SCI après bascule (parce que l’émulateur ne le faisait pas) pourraient changer ; TAS/timing.

**12-03c — Reset VDP1 DRAM/VRAM, VDP2 complet et SCSP absent lors de la bascule**  
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_devices.c:1165-1167` ne remet à zéro que `vdp2_regs+0x00` (TVMD), `+0x0e` (RAMCTL), `+0x20` (BGON) ; `vdp1` (VRAM/registres) et `vram` VDP2 ne sont pas touchés ; `state.scsp`/DSP/voix ne sont pas réinitialisés (seul `saturn_snd_command(s,0)` arrête le 68000) ; `saturn_smpc_set_clock`/`saturn_cd_clock_changed` (`saturn_cd.c:1249-1259`) ne rescale que les délais CD.
- **PREUVE DOC** : ST-162-R1 p. 3 : tableau « Reset Devices » : VDP1 → « DRAM (previous content destroyed) » ; VDP2 → « SCSP (OFF) » ; « VDP1, 2, SCSP: All previous settings are invalid. Must be reset. » ST-169 p. 30-31 : « VDP1, VDP2, SCU, SCSP: Default value during power on… VRAM: Not retained. » ; ST-077-R2 p. 3-4 : SCSP registres/RAM.
- **IMPACT** : moyen. Après bascule, VDP1 garde ses registres/VRAM, VDP2 garde ses tables/VRAM/registres autres que TVMD/RAMCTL/BGON, la SCSP garde registres/slots/DSP/voix ; un jeu qui ne réinitialise pas tout (ou qui teste l’état « détruit ») voit un état différent de la console. La VRAM « non retenue » restant intacte est plus permissive (pas de plantage pour jeux valides qui réinitialisent).
- **CORRECTION** : dans le reset de bascule, réinitialiser VDP1 (au moins état/registres et marquer VRAM détruite ; idéalement remplir selon le reset matériel), VDP2 complet (pas seulement 3 registres), SCSP (registres/slots/DSP/mémoire ? attention à la RAM son que ST-169 ne liste pas comme non retenue ? « Work RAM: Retained » ; la sound RAM n’est pas mentionnée ; par prudence réinitialiser registres + DSP + voix, pas la RAM son), SCU complet ; effort L. Test : écrire des registres VDP1/VDP2/SCSP, basculer, vérifier valeurs par défaut.
- **RISQUE** : moyen/élevé ; réinitialiser la SCSP/VDP1 peut changer le son/l’image après bascule ; TAS et captures.

**12-03d — NMI au maître « vérifié par le test clock_change » : faux pour le chemin HLE**  
- **VERDICT : CONFIRMÉ** (défaut = HLE-02c ; l’affirmation de test de l’audit est fausse)
- **PREUVE CODE** : `saturn_hle_sys.c:101-114` (CKCHG écrasé par commande 0, pas de NMI) ; `saturn_devices.c:672-675` (NMI seulement si CKCHG va au bout) ; test `m0boy/tests/saturn_hle_test.c:131-146` :
  `CHECK(c->pc == 0x06050000u && c->sr == 0x10u && c->r[6] == 0x10u && r32(0x06000324u) == 1);`
  `CHECK((uint32_t)s.state.frame - frame == (wait ? 3u : 0u));` — aucune vérification de `master_nmi_pending` ni d’un handler NMI. 
- **PREUVE DOC** : ST-162-R1 p. 3 : « NMI to its existed status after the process » ; ST-169 p. 30-31 : NMI à la fin de CKCHG.
- **IMPACT** : faible/moyen (voir HLE-02c) ; l’audit surestime la couverture de test.
- **CORRECTION** : voir HLE-02c et ajouter un test de NMI au test `clock_change` (vérifier `master_nmi_pending` ou vecteur 11 exécuté). Effort S (test) + S/M (code). 
- **RISQUE** : moyen (NMI prématuré).

**12-03e — Le HLE ne change pas réellement la fréquence PAL**  
- **VERDICT : CONFIRMÉ** (même défaut que 12-01b ; le HLE écrit le bit 320/352 et `saturn_smpc_set_clock`, qui ne distingue que 320/352, pas NTSC/PAL)
- **PREUVE CODE** : `saturn_hle_sys.c:108-112` : `saturn_bus_write(s, 0x06000324u, 4, mode); saturn_bus_write(s, SATURN_VDP2_REGS, 2, mode); ... saturn_smpc_set_clock(s, (int)mode);` ; `saturn_devices.c:630-635` : `s->state.smpc_dot352 = dot352 != 0; saturn_cd_clock_changed(s, old_dot352);` — pas de PAL.
- **PREUVE DOC** : ST-169 p. 3 (4 fréquences NTSC/PAL × 320/352) ; ST-162-R1 p. 3 (bascule 320/352).
- **IMPACT** : voir 12-01b (faible/moyen).
- **CORRECTION** : voir 12-01b. Test : basculer 320/352 en PAL et vérifier la fréquence logique.
- **RISQUE** : voir 12-01b.

### 12.4 Rendu, entrelacement, présentation et image

**12-04a — « Largeur HRESO fausse à 352/640 » (renvoi §2) et « largeur/640 fautifs »**  
- **VERDICT : RÉFUTÉ** (le code décode correctement HRESO ; voir aussi 12-01c)
- **PREUVE CODE** : `saturn_vdp.c:1505-1508` :
  `const unsigned tvmd = reg(s, 0x00);`
  `const unsigned xs = (tvmd & 2) ? 2 : 1;              // HRESO bit 1: hi-res (640/704); the VDP1 layer stays 320 wide`
  `const unsigned ys = ((tvmd >> 6) & 3) == 3 ? 2 : 1;  // LSMD double density: 480 lines`
  `const unsigned width = ((tvmd & 1) ? 352 : 320) * xs;`
  → 320 (00), 352 (01), 640 (10), 704 (11). Le shader `vdp2.comp` doit utiliser la même largeur (vérifié dans §2 par l’audit ? l’exemple de l’utilisateur le confirme : `tvmd&1` / `tvmd&2` donnent 320/352/640/704). 
- **PREUVE DOC** : ST-058-R2 p. 18 (HRESO 000/001/010/011 = 320/352/640/704) ; ST-013-R3 p. 37 (largeurs et horloges VDP) ; ST-058 p. 12-13 Table 2.1 (résolutions 320/352/640/704).
- **IMPACT** : nul (le rendu est correct de ce point de vue) ; l’audit a confondu les numéros de bits (bit0=352, bit1=×2).
- **CORRECTION** : aucune ; corriger l’audit (§2.1, §12.4, §14.1). Test : `saturn_vdp` avec TVMD HRESO=00/01/10/11, vérifier `width` 320/352/640/704 et la taille du buffer.
- **RISQUE** : nul.

**12-04b — Couche de présentation (suréchantillonnage, marges 16:9, filtres, scanlines, interpolation d'images) non vérifiable au regard des manuels Sega**  
- **VERDICT : SANS OBJET** (fonctions d’affichage propres à l’émulateur, hors documentation Sega)
- **PREUVE CODE** : `video/saturn_vulkan.c:618-690,780-805` (lecture `SATURN_SCALE/WIDE/FILTER/AA/CRT/MESH/ROTATION/SMOOTH`, `wanted_scale`, `wanted_smooth` défaut « 1 », `weave`) ; `saturn_present.c:30-40,120-162` (CRT, AA, placement aspect 4:3 ajusté par la marge, `place`/`picture_lines`) ; `saturn_smooth.h:1-322` (formes jointes, défilements, palettes, rotation à mi-chemin) ; `saturn_port_core.h:513,995-1000` (`SATURN_OVERCLOCK`).
- **PREUVE DOC** : ST-013-R3 et ST-058-R2 décrivent le signal VDP1/VDP2 et les résolutions, pas la mise à l’échelle/filtrage/scanlines côté hôte ; aucune spécification Sega sur `SATURN_SMOOTH` etc.
- **IMPACT** : nul sur l’état émulé ; visuel seulement (par défaut en Vulkan `SATURN_SMOOTH=1`, `SATURN_SCALE=auto`, `SATURN_WIDE=window` modifient l’image par rapport à une sortie 4:3 native — pour une image « console » : `SATURN_SMOOTH=0`, `SATURN_SCALE=1`, `SATURN_WIDE=0`, `SATURN_CRT=0`, `SATURN_AA=0`, sans `SATURN_DEINTERLACE`).
- **CORRECTION** : aucune (extensions documentées dans §13.3) ; test : `saturn_smooth`, `saturn_vulkan` (parité CPU/Vulkan), `saturn_deinterlace`.
- **RISQUE** : nul (options d’affichage).

**12-04c — « Rendu partiel (les statuts §1/§2 s'appliquent) »**  
- **VERDICT : SANS OBJET** dans cette section (renvoi à §1/§2 hors périmètre de ce rapport ; le seul exemple cité ici, HRESO/640, est réfuté en 12-04a/12-01c ; les autres limitations §1/§2 — VDP1 primitives, composition GPU, RBG1, etc. — ne sont pas réexaminées ici).
- **PREUVE CODE** : `saturn_vdp.c:1503-1666` (`saturn_render` logiciel) ; `video/saturn_vulkan.c:1316-1340` (`saturn_vulkan_render`) ; renvois d’audit §1/§2.
- **PREUVE DOC** : ST-013-R3 (VDP1) et ST-058-R2 (VDP2) décrivent les primitives/composition ; les écarts listés §1/§2 relèvent de ces sections, pas du rendu d’horloge de §12.4.
- **IMPACT** : variable selon les écarts §1/§2 (non rejugés ici) ; la largeur HRESO n’en fait pas partie.
- **CORRECTION** : aucune dans §12 ; traiter §1/§2 séparément ; retirer HRESO/640 de la liste. Test : renvoi aux tests §1/§2.
- **RISQUE** : nul.

**12-04d — Entrelacement simple densité (LSMD=10) traité comme non entrelacé ; ODD non alterné ; pas de commutation de champs/sortie 480i**  
- **VERDICT : CONFIRMÉ** (sauf point ODD déjà compté en 12-02a ; ne pas recompter comme défaut distinct ? voir ci-dessous : un seul défaut « mode simple densité/entrelacement de sortie » confirmé, ODD déjà 12-02a)
- **PREUVE CODE** : `saturn_vdp.c:1507` : `const unsigned ys = ((tvmd >> 6) & 3) == 3 ? 2 : 1;` — LSMD=10 (valeur 2) donne `ys=1`, donc traité comme non entrelacé (hauteur 224/240/256, une seule image) ; LSMD=11 (valeur 3) donne `ys=2` (448/480/512 lignes). `saturn_devices.c:74-80` ODD figé (voir 12-02a) ; aucun échange de champs / signal 480i dans `saturn_vdp.c`/`saturn_present.c` (sortie progressive doublée ou tissée via `saturn_smooth.h` et `SATURN_DEINTERLACE`, option off par défaut).
- **PREUVE DOC** : ST-058-R2 p. 14 §2.2 : « The single-density interlace mode is 2 fields (1/30 sec.) p […]» ; ST-058 p. 17 : LSMD 10 = single-density interlace, 11 = double-density. ST-013 p. 14-16 : 1/60 s par champ, deux champs par trame, champs pairs/impairs.
- **IMPACT** : faible/moyen. En simple densité l’image statique est identique (même contenu), mais le champ n’est pas commuté (ODD faux, pas de 480i réel) ; les jeux qui lisent ODD pour synchroniser un effet d’entrelacement ou un rendu 240p/480i voient un comportement différent ; l’affichage sur téléviseur entrelacé n’est pas reproduit (sortie progressive).
- **CORRECTION** : distinguer LSMD=10 de non-entrelacé dans l’état vidéo (deux champs par trame, ODD alterné, même image) ; pour la sortie, fournir un mode entrelacé (ou documenter la limite de la sortie progressive) ; effort M. Test : `saturn_deinterlace`/`saturn_vdp1_interlace` étendus à LSMD=10 (ODD alterne, image identique) et LSMD=11 ; vérifier 480i si un mode sortie existe.
- **RISQUE** : moyen ; toucher LSMD/ODD peut changer les tests vidéo et la synchronisation des jeux qui lisent TVSTAT ; TAS vidéo.

**12-04e — « Double densité dessinée sur 448/512 lignes » (oubli de 480)**  
- **VERDICT : RÉFUTÉ pour l’omission** (le code gère aussi 480 : `height = (vres==0?224:vres==1?240:256) * ys` = 448/480/512 pour `ys=2`) ; le fond « double densité non conforme » n’est pas démontré ici (le code double bien les lignes 448/480/512)
- **PREUVE CODE** : `saturn_vdp.c:1507-1511` : `ys = ((tvmd>>6)&3)==3 ? 2 : 1; const unsigned vres = (tvmd>>4)&3; const unsigned height = (vres==0?224:vres==1?240:256)*ys;` → 448, 480, 512.
- **PREUVE DOC** : ST-058-R2 p. 12-13 Table 2.1 : résolutions 320/352/640/704 × 224/240/256 et, en entrelacement, 448/480/512 ; ST-013 p. 14-16.
- **IMPACT** : nul (simple erreur de rédaction de l’audit) ; le rendu double densité 480 existe en hauteur (les champs séparés/échange des buffers sont testés par `saturn_deinterlace`).
- **CORRECTION** : aucune (corriger l’audit). Test : TVMD LSMD=11, VRESO=01 → hauteur 480 (déjà couvert indirectement).
- **RISQUE** : nul.

---

## Section 13 — Écarts volontaires (mesures Saturnus)

### 13.1 Mesures Saturnus intégrées au modèle

**13-01 — VDP1 : crédit 263 cycles, coûts par pixel/ligne/commande, effacement au premier échange, etc.**  
- **VERDICT : SANS OBJET** (mesures Saturnus sans table équivalente dans ST-013 ; écarts volontaires documentés)
- **PREUVE CODE** : `saturn_vdp.c:175-177,220,267,670-706,758,831,962-976` (crédits/coûts/effacement) ; `saturn_devices.c:678-694` (événement VDP1, crédit 263) ; commentaires citent Saturnus (`VDP1::Update`, `StartDrawing`, `DrawLine`, `PlotPixel`).
- **PREUVE DOC** : ST-013-R3 §4/§6 ne fournit pas de table de cycles par commande ; seule mention d’environ 30 cycles pour ENDR (p. 51) et « 5 cycles » de pré-clipping (ST-013-SP1 p. 4). ST-013-R3 §2.1-2.4 p. 17-23 décrit la VRAM/framebuffers/registres, pas les cycles CPU.
- **IMPACT** : faible/moyen sur la cadence du dessin VDP1 (un jeu qui compte sur le nombre de pixels par trame peut dériver légèrement) ; nécessaire à la synchronisation des films Saturnus.
- **CORRECTION** : aucune ; garder ces constantes pour TAS ; si une mesure matérielle existe, ajouter un profil. Test : `saturn_vdp1_row_test`, `saturn_overclock`, `saturn_vdp1_gpu_test` (parité pixels, pas temps).
- **RISQUE** : élevé si on modifie (TAS/sync VDP1) ; ne pas toucher.

**13-02 — VDP2/synchro : 427/455 points, bordures VBlank/HBlank, échange au premier HBlank après VBlank-OUT, HBlank lignes visibles, état laissé par le BIOS US 1.00a**  
- **VERDICT : SANS OBJET** (modèle Saturnus ; la seule partie vérifiable contre ST-013/ST-169 — le groupement 320/640 vs 352/704 — est conforme, voir 12-01c ; les bords ne sont pas tabulés par ST-058)
- **PREUVE CODE** : `saturn_devices.c:10-49,68-84,756-870,449-470` ; commentaires « Saturnus vdp2.cpp HTimings/VTimings » ; échange `l.859-870` (`vdp1_exchange` au `(out_lines+1)*line`).
- **PREUVE DOC** : ST-058-R2 §2.1-2.5 p. 12-23 (modes, 263/313 lignes, TVSTAT/HCNT/VCNT) ne donne pas les nombres de points/ligne ni les lignes exactes de VBlank ; ST-013 p. 37 donne les horloges (320/640 basses, 352/704 hautes) — conforme au code.
- **IMPACT** : faible (déjà couvert par 12-02f) ; synchronisation NiGHTS/TAS dépend de ces constantes.
- **CORRECTION** : aucune ; corriger le commentaire inversé de `saturn_devices.c:9-11` ; test : `saturn_hblank`, `saturn_hle_test`.
- **RISQUE** : élevé sur TAS/vidéo si modifié ; ne pas toucher.

**13-03 — SCU : latch d'interruption Saturnus (`SAT_SCU_LATCH=1`), timings DSP/DMA (granularité 64 cycles, coûts B-bus/A-bus), ports write-only à 0, latence de bus**  
- **VERDICT : SANS OBJET** (ST-097 ne décrit pas ce latch ni les coûts par cycle ; comportement observé Saturnus)
- **PREUVE CODE** : `saturn_devices.c:157-164` : `#ifndef SAT_SCU_LATCH #define SAT_SCU_LATCH 1 // Saturnus behaviour; 0 gives the plain status bit of Ymir` ; `l.166-181` `scu_latch_update` ; `l.207-211` `saturn_irq_ack` ; `saturn_scudsp.c:1,279-290,499,584` : `d->cycle_acc > 64 → 64` (granularité), coûts `BBusRW_DB`/`ABusRW_DB`, `if (off == 0x84 || off == 0x88) … write-only ports answer zero, as in Saturnus`.
- **PREUVE DOC** : ST-097-R5 §2.2 p. 27-33 décrit les sources/niveaux/vecteurs et §3.5 p. 57-61 IMS/IST/AIACK, mais ne décrit pas le latch `RecalcMasterIntOut` ni les coûts par cycle du DSP ; pas de phrase sur les ports write-only du DSP SCU (seule ST-240 décrit le DSP SCU, hors latch).
- **IMPACT** : faible sur les jeux (IRQ SCU/DSP correctes) ; peut différer du matériel sur des IRQ masquées sur deux VBlank (le latch Saturnus donne deux IRQ VBlank, Ymir une seule) → TAS dépend du profil.
- **CORRECTION** : aucune ; garder le choix Saturnus par défaut pour TAS, éventuellement exposer `SAT_SCU_LATCH=0` ; test : `saturn_hblank`, `saturn_scu_dsp`, `saturn_scu_dma`, `saturn_dma_end`.
- **RISQUE** : élevé si on change le latch (TAS) ; ne pas toucher.

**13-04 — SH-2 : coûts B-bus/on-chip/cache/profils `SAT_COMPAT_PROFILE` 0-3, cache d'instruction non émulé**  
- **VERDICT : SANS OBJET** (profils et cache d’instruction absent : choix volontaire de compatibilité TAS ; le détail « écritures 19/13/11/5 » de l’audit est inexact : 19/32, 11, 5)
- **PREUVE CODE** : `sh2.c:114-121` : `#ifndef SAT_COMPAT_PROFILE #define SAT_COMPAT_PROFILE 0` ; `l.125-149` profils 1-3 (MAC.L/W `timestamp++`, GBR RMW, MUL/DMUL, TAS, TRAPA, RTE) ; `l.463-471` : `bbus_read_cost` 48/28/40 ; `bbus_write_wait` SCSP `width==4?32:19`, VDP1 11, VDP2 5 (pas de 13) ; `l.1591-1592` : « Instruction fetches bypass the cache model, as Saturnus doe […]» ; `saturn_devices.c:323-329` `dma_word_cost` SCSP 13 (le 13 appartient au DMA SCU, pas aux écritures B-bus SH-2).
- **PREUVE DOC** : sh7604 §8 p. 213-229 décrit le cache SH7604 (4 Ko, 64 entrées × 4 voies, ligne 16 o, CCR) et §7 les temps d’attente ; ST-097 §3.3-3.5 (A-bus) et ST-013 p. 19 (« accès B-bus peuvent attendre >10 cycles »), ST-058 §3.3 (accès VDP2) donnent des ordres de grandeur mais pas les valeurs 48/28/40/19/11/5. ST-162-R1 p. 3 (bascule) et ST-169 p. 3 (fréquences).
- **IMPACT** : moyen sur le timing fin des jeux (cache d’instruction absent : code automodifié sans purge plus permissif, boucles en cache moins rapides qu’un SH7604 réel) ; les profils permettent de rejouer les TAS Saturnus/Ymir/Yabause.
- **CORRECTION** : corriger le commentaire/doc (retirer le 13 des écritures B-bus, mettre 19/32,11,5) ; implémenter le cache d’instruction si l’on veut le matériel (effort L, risque TAS). Test : `saturn_bus`, `saturn_cache`, `saturn_dmac`, `saturn_code`, `saturn_traces`.
- **RISQUE** : élevé sur TAS si on active le cache d’instruction ou change les coûts ; ne pas toucher par défaut.

**13-05a — SCSP/68000 : « repli des sources 8-10 sur la source 7 (Saturnus) » présenté comme un écart à ST-077**  
- **VERDICT : RÉFUTÉ** (conforme à ST-077 p. 98 ; voir SCSP-07a)
- **PREUVE CODE** : `saturn_m68k.c:100-109` (l.104 `if (pend & ~0xffu) pend = (pend & 0xffu) | 0x80u;`) ; commentaire cite Saturnus mais le comportement est doc-conforme.
- **PREUVE DOC** : ST-077-R2 p. 98, Figure 4.65 et phrase « In the example of bit 7, timers B, C and MIDI output interr […]»
- **IMPACT** : nul.
- **CORRECTION** : corriger le commentaire/audit ; aucune modification. Test : SCILV bit7 → niveau commun timers B/C/MIDI/sample.
- **RISQUE** : nul.

**13-05b — Ratio d'horloge sonore (394240/420092) présenté comme « mesures Saturnus » ; l'audit cite 26,84659**  
- **VERDICT : RÉFUTÉ** (les constantes correspondent exactement aux fréquences documentées ST-169 26,8741/28,6364 MHz ; seule la coquille de commentaire `26.84659` est fausse)
- **PREUVE CODE** : `saturn_m68k.c:354-357` ; `11289600/0.420092 = 26.8741 MHz`, `11289600/0.394240 = 28.6364 MHz` ; commentaire `l.352-353` « 26.84659 MHz or 28.63636 MHz » (coquille).
- **PREUVE DOC** : ST-169-R1 p. 3 : 26,8741 / 28,6364 MHz (NTSC) ; ST-077-R2 p. 10 : 11,2896 MHz.
- **IMPACT** : nul (valeur juste) ; le commentaire peut induire en erreur.
- **CORRECTION** : corriger le commentaire `l.353` en 26,8741 ; aucun changement de constante. Test : vérifier le ratio constant via `saturn_snd_tick` / fréquence dérivée.
- **RISQUE** : nul.

**13-05c — Tranches de 64 cycles son (au lieu d'un cycle par cycle)**  
- **VERDICT : SANS OBJET** (granularité d’implémentation, bornée à une instruction/une tranche ; option `SATURN_SND_SLICE`)
- **PREUVE CODE** : `saturn_m68k.c:359-369` : `SATURN_SND_SLICE` défaut 64, borné 1..65536 ; `l.380-432` `saturn_snd_tick` : budget en millièmes de cycle son, boucle `run_core`, coupe aux échantillons (`sample_acc >= 256`, l.409-411), excédent reporté (`budget -= run*1e6`).
- **PREUVE DOC** : ST-077-R2 p. 10 : 11,2896 MHz ; p. 21 : 22,68 µs par échantillon (44,1 kHz) ; aucune notion de tranche d’ordonnancement côté doc.
- **IMPACT** : faible (gigue de quelques cycles sur les écritures de registres en bord de tranche ; un échantillon = 256 cycles son, la tranche par défaut 64 est sous-échantillon).
- **CORRECTION** : aucune ; test : mesurer la gigue avec `SATURN_SND_SLICE=1` vs 64 sur `saturn_sound_cpu`/`saturn_sound`.
- **RISQUE** : réduire la tranche change les timings/TAS ; ne pas modifier par défaut.

**13-05d — Tables d'enveloppe et de LFO « présentées comme mesures Saturnus/AICA »**  
- **VERDICT : INCERTAIN** (temps d’enveloppe : table AICA externe, non Saturnus, absente du dossier ; tables LFO conformes ST-077 4.21/4.24)
- **PREUVE CODE** : `saturn_scsp_sound.c:46-64` (commentaire « Sega's table for the AICA » + `EG_RATES`, pas de mesure Saturnus) ; `l.76-89` : `lfo_freq_centihz[32] = {17,19,23,27,34,39,45,55,68,78,92,110,139,160,187,227,287,331,392,479,615,718,860,1080,1440,1720,2150,2870,4310,5740,8610,17230}` = 0,17..172,3 Hz exactement ST-077 p. 77 Table 4.21 ; `plfo_q16[8] = {0,265,513,1029,2117,4378,9240,21650}` et `alfo_steps[8] = {0,4,9,16,32,64,128,256}` = centièmes/± cents et dB de Table 4.24 p. 79 (7..494 cents ; 0,4..24 dB).
- **PREUVE DOC** : ST-077-R2 p. 77 Table 4.21 (fréquences exactes) et p. 79 Table 4.24 (7, 13.5, 27, 55, 112, 230, 494 cents ; 0,4, 0,8, 1,5, 3, 6, 12, 24 dB) : LFO conforme ; p. 41-43 : EG donne seulement AR/D1R/D2R/RR « minimum/maximum », pas de table de temps ; le commentaire AICA n’a pas de source dans le dossier.
- **IMPACT** : faible/moyen pour les durées d’enveloppe (voir SCSP-02a) ; nul pour les LFO.
- **CORRECTION** : corriger la doc (distinguer tables ST-077 exactes et table AICA hors dossier) ; ajouter la source AICA ou un test oracle pour les enveloppes. Effort S (doc).
- **RISQUE** : modifier les tables d’enveloppe change tout l’audio/TAS ; ne pas toucher sans oracle.

**13-05e — Table de temps d'instruction 68000 : choix du manuel MC68000 plutôt que Saturnus « trop rapide »**  
- **VERDICT : SANS OBJET** (choix propre au dépôt, source MC68000 User's Manual absente du dossier ; voir 68000-02a/02b)
- **PREUVE CODE** : `m68k_time.h:1-9` (table manuel) ; `m68k_interp.h:16-18` (`M68K_ADJUST`) et `l.261-262` (corrections Saturnus JSR/RTS) ; `memscan/tests/test_saturn_m68k_timing.c:1-6` : « The Saturn 68K is a stock MC68EC000… The Saturnus oracle do […]»
- **PREUVE DOC** : aucun manuel MC68000 User's Manual dans le dossier ; ST-077 p. 10 ne donne que la fréquence. Le commentaire du test citant Saturnus n’est pas une source Sega.
- **IMPACT** : moyen sur le timing du driver ; les corrections Saturnus (JSR/RTS) mélangent deux références.
- **CORRECTION** : voir 68000-02a/02b ; ajouter la référence manquante et tester. Effort M.
- **RISQUE** : élevé sur TAS/audio si changement.

**13-06a — SMPC : délais 92 horloges pour SNDON/SNDOFF/RESENAB/RESDISA, 3 VBlank-In pour CKCHG au lieu de ~100-110 ms**  
- **VERDICT : CONFIRMÉ** (écarts à ST-169/ST-162-R1, volontaires pour Saturnus)
- **PREUVE CODE** : `saturn_devices.c:1157-1159` (92 horloges pour `$06/$07/$19/$1A`, 300 cycles pour les autres) ; `l.1171-1184` (3 VBlank-In pour CKCHG) ; commentaires « Saturnus smpc.cpp ».
- **PREUVE DOC** : ST-169-R1 p. 25-26 : SNDON/SNDOFF « Execution Time max XXX min 30 µsec » ; p. 30-31 : CKCHG « 100 msec + α » ; ST-162-R1 p. 3 : « about 110 ms ».
- **IMPACT** : faible/moyen (voir 68000-06a-2 et 12-03a) ; TAS calé sur Saturnus.
- **CORRECTION** : aucune par défaut (Saturnus/TAS) ; exposer un profil « durées ST-169 » (120 horloges pour 30 µs, ≥100 ms pour CKCHG). Effort M-L. Test : mesurer les durées.
- **RISQUE** : élevé sur TAS ; option obligatoire.

**13-06b — SMPC : timings INTBACK à 4 MHz, scan optimisé 5000 horloges avant VBlank, SF sur toute écriture du port, priorité des zones `UJKEBTAL`**  
- **VERDICT : SANS OBJET** (modèle d’oracle pour le timing/auto-zone ; cohérent avec ST-169/ST-162 pour les points documentés)
- **PREUVE CODE** : `saturn_devices.c:1076-1090` (`smpc_cycles` 4 MHz) ; `l.1081-1118` (`intback_schedule` 120+2×380 + ports, `intback_time_optimised` attend VBlank, 5000 horloges avant VBlank) ; `l.1247` (`SMPC_SF` sur écriture du port SF, commentaire Saturnus) ; `l.1044-1057` (`smpc_area_code` priorité `UJKEBTAL` sur 16 octets).
- **PREUVE DOC** : ST-162-R1 p. 21 : « Do not issue a command after issuing the IntBack command until the next V-Blank IN » ; « Issue a IntBack command 14 ms before the specified V-Blank IN » ; « peripheral acquisition begins in such a way that the periph […]» ; « Command process time may vary between 20 µs to 100 µs, beca […]» ; ST-169 §2.4 p. 45-66 donne OREG9/OREG10 et les codes de zone mais pas la priorité `UJKEBTAL` (règle d’auto-région du dépôt/Mednafen, pas une console réelle qui a une zone fixe).
- **IMPACT** : faible ; la priorité `UJKEBTAL` est un choix d’auto-détection (une console réelle a un code fixe), sans effet sur jeu si le disque est mono-zone ; 5000 horloges ≈1,25 ms est proche du « 1 ms avant VBlank » documenté ; SF sur écriture du port SF est une approximation d’oracle.
- **CORRECTION** : corriger seulement le scan des zones à 10 octets (`.saturn_hle_sys.c:46`, `saturn_devices.c:1054`) pour respecter ST-040 p. 27 ; le reste est choix volontaire. Effort S. Test : `saturn_pad`, `saturn_hle_services`.
- **RISQUE** : faible ; `UJKEBTAL` multi-zone est nécessaire pour les disques `JTUE` (TAS/jeux) ; ne pas changer.

**13-07 — Bloc CD : horloges 11,2896/28,63636, rapport 187065, secteur 75264, délais HIRQ, états conservés à Initialize, seek Saturnus vs matériel, SPIN**  
- **VERDICT : SANS OBJET** (mesures/choix Saturnus ; borne de seek 500 ms non sourcée dans le dossier, Overview Manual absent ; cadence 150 secteurs/s conforme : 75264 horloges CD = 6,667 ms à 11,2896 MHz vs 6,7 ms ST-162)
- **PREUVE CODE** : `saturn_cd.c:47-100` (conversion horloges CD, `cd_clocks`, delais HIRQ, `REPORT_SECTOR_DELAY`/`PERIODIC_REPORT`), `l.282-371` (`CD_CLOCK_TO_SH2`, `sector_cycles` 75264, `pickup_period` 150/75, `seek_time` modèle matériel `(distance*30*frame/90000)` plafonné à `30*frame`=500 ms vs modèle Saturnus 256000+4×secteur+course/300000/2), `l.1249-1259` (`saturn_cd_clock_changed`), `saturn_cd_reset` `l.1266-1290`, `<=` etc.
- **PREUVE DOC** : ST-162-062094 p. 13 (?) « At standard playing speed : 13.3 ms ; At double playing spe […]» (cadence de commande/rapport) ; ST-162-062094 p. 37 (?) statut PAUSE 2 secondes après TOC (fichier txt ligne 1569 « PAUSE occurs two seconds after TOC read at frame 0 (FAD=150=96H) ») ; ST-077 n’entre pas dans le détail du bloc CD. La borne 500 ms est citée par le code depuis le *Sega Saturn Overview Manual* §3.6 tableau 3.10, absent du dossier ; 13-APR-94 p. 7 ne la donne pas.
- **IMPACT** : faible/moyen ; les temps de seek/lecture observés par les jeux diffèrent entre modèle matériel (500 ms max) et Saturnus (pour TAS) ; le modèle matériel est par défaut (`seek_reference=0` initialisé par `memset`), bon choix hors films. Le SPIN par défaut en pause est une mesure Saturnus (commentaire l.302-310) qui peut changer les rapports SCDQ en pause.
- **CORRECTION** : ajouter le tableau 3.10 de l’Overview Manual (ou confirmer la borne 500 ms) au dossier ; aucun changement de code par défaut. Test : `saturn_cd`, `saturn_cd_speed_1/8` (vérifient 500 ms ±1 trame et le modèle Saturnus).
- **RISQUE** : élevé sur TAS CD si on change le modèle/SPIN ; ne pas toucher au défaut.

**13-08 — Sauvegarde interne : mux paire/impaire + formatage au reset, cartouche backup CS1 optionnelle, RAM 4 Mio effacée au reset**  
- **VERDICT : CONFIRMÉ** (fidélité de la sauvegarde interne : mux et formatage ; cartouche backup optionnelle et RAM cart effacée traitées en CART-01a/CART-01b et couvertes par CART-02)
- **PREUVE CODE** : `sh2.c:940-946` (lecture paire $FF/impair donnée, plage `$00180000-$001FFFFF`), `l.1236-1239` (écriture impaire seulement) ; `saturn_bus.c:175-177` (formatage au reset) ; `l:194-212` (cartouche backup CS1 optionnelle) ; `l.142-148` (`if (cart_ram_enabled) memset(s,0,sizeof *s)` → RAM cart effacée au reset).
- **PREUVE DOC** : ST-097-R5 p. 4 : Backup-RAM 64 Kio `$00180000` ; ST-162-R1 p. 39 : « The built-in backup memory is 32 Kbyte » ; p. 40-44 : device 0/1 ; ST-079B p. 4-5 : initialisation automatique de la sauvegarde interne ; ST-TECH-47 §10 : « When you changed a system clock using SYS_CHGSYSCK(), the c […]» (pas de phrase sur reset ; effacer au reset est conservateur). Pour la cartouche backup CS1, aucune spec Sega (voir CART-01a).
- **IMPACT** : faible (sauvegarde interne conforme ; cartouche optionnelle non persistée ; RAM cart effacée au reset comme le matériel peut l’être — les jeux réinitialisent de toute façon).
- **CORRECTION** : aucune pour la sauvegarde interne ; voir CART-01a pour la persistance/integration BUP de la cartouche. Test : `saturn_bup`, `saturn_native`, `saturn_bus`.
- **RISQUE** : faible.

**13-09 — BIOS HLE : zone de travail/valeurs observées US 1.00a, tables de vecteurs/stubs, chemins disque par commandes CD, valeurs retour services CD/PER/BUP, compteurs 104/456/128**  
- **VERDICT : SANS OBJET** (observations hors manuels ; profils/variantes non validées et compteurs traités en HLE-01c et HLE-03b)
- **PREUVE CODE** : `saturn_hle_mem.c:128-223` (zone/vecteurs/stubs), `saturn_hle_boot.c:14-37,40-218` (écrans/header), `saturn_hle_cd.c:114-120,130-479` (services disque), `saturn_hle_profile.c:15-116` (profils), `saturn_hle_core.c:16-83` ; les valeurs `$240 "2RDY"`, `$248 $2000`, `$290=3` (via boot) sont commentées « observations ».
- **PREUVE DOC** : ST-162-R1 p. 1-13 (VBR/tables/services), ST-079B p. 3-13 (séquence boot), ST-040 (format disque) : ces manuels décrivent les services/structures, pas les adresses internes/valeurs observées ni les compteurs de trames.
- **IMPACT** : faible/moyen selon les jeux (services publiés OK ; écrans de boot et profils non-US/JP variables ; voir sections 10).
- **CORRECTION** : aucune pour les observations ; valider les profils (HLE-01c) et les durées (HLE-03b) avec captures réelles ; documenter les valeurs observées. Effort M-L. Test : `saturn_hle` (memscan et m0boy), `saturn_hle_services`.
- **RISQUE** : moyen si on modifie les tables/vecteurs (jeux, TAS HLE).

### 13.2 Simplifications assumées et choix de rendu

**13-10 — Rendu VDP2 logiciel volontairement simplifié (pas d'ombres, mosaïque, line screen, rotation affine sans table de coefficients, pas de RBG1, fenêtres non signées, PLSZ=2 divergent) ; Vulkan « référence complète »**  
- **VERDICT : CONFIRMÉ** (limitations réelles du chemin logiciel au regard de ST-058, assumées ; en revanche « Vulkan référence complète » est inexact, l’audit §2 listant lui-même RBG1 partiel, gradation RBG0 non supportée, over2 non alterné, PLSZ=2 divergent, etc.)
- **PREUVE CODE** : `saturn_vdp.c:1108-1666` (`window_span`/`window_cut` signés non gérés : `v2w` lit non signé, l.1427-1455 ; pas de RBG1 dans `bg_setup`/boucle de composition ; PLSZ=2, etc.) ; `tests/saturn_vdp2_gpu_test.c:2-4` (commentaire) ; shaders `video/shaders/vdp2.comp` (fenêtres signées `signExtend16` l.862-888, mais RBG1/over2 partiels selon §2).
- **PREUVE DOC** : ST-058-R2 ch. 8 p. 179-198 (fenêtres signées, lignes normales 16 bits signées), ch. 11 p. 224-235 (priorités), ch. 12 p. 233-240 (calcul couleur), ch. 14 p. 256-263 (ombres), ch. 15 p. 265-... (mosaïque/line screen), ch. 5-7 (RBG0/RBG1, rotation, coefficients) : ces fonctions sont documentées et requises pour une image fidèle ; le chemin logiciel ne les implémente pas toutes, le shader Vulkan en implémente davantage mais pas tout.
- **IMPACT** : moyen sur le chemin de repli logiciel (deepeel/les tests sans Vulkan : image différente des jeux utilisant ombres/mosaïque/line screen/RBG1/PLSZ=2/rotation à coefficients) ; faible en jeu normal via Vulkan pour les fonctions couvertes, mais les limitations Vulkan restantes (listées §2) affectent encore certains jeux.
- **CORRECTION** : compléter `saturn_vdp.c` (fenêtres signées, PLSZ=2, RBG1/ombres/mosaïque/line screen/rotation coefficients) et le shader Vulkan (RBG1/gradation RBG0/over2) ; effort L (plusieurs centaines de lignes) ; le chemin logiciel peut rester un éclaireur documenté. Test : `saturn_vdp`, `saturn_vdp2_gpu_test`, `saturn_vulkan`, `saturn_frame_audit`.
- **RISQUE** : moyen ; modifier le rendu change les captures/tests et éventuellement les performances ; ne pas casser le repli rapide.

**13-11 — HLE : boot synthétique, commandes son manquantes + moteur de synthèse, lecteur CD/MPEG absent + relance automatique après SYS_EXECDMP, SYS_PCLRMEM non exposé, PER_Init réaffecté à l'initialisation BUP**  
- **VERDICT : CONFIRMÉ** (limitations fonctionnelles HLE-03a/03c, HLE-05a/05c, HLE-02d ; le libellé « PER_Init réaffecté » est douteux, voir HLE-06b/HLE-06c)
- **PREUVE CODE** : `saturn_hle_boot.c:40-263,266-306` (écrans générés, relaunch) ; `saturn_hle_sound.c:86-263,288-397,833-1035` (programme 68000 généré, dispatch partiel, synthèse) ; `saturn_hle_sys.c:368-380` (`SYS_EXECDMP` relance) ; `saturn_hle_bup.c:259-273` (`saturn_hle_per_init` → `bup_hle_init`, `per_entry` → 0).
- **PREUVE DOC** : ST-079B p. 6-11 (logo, Set Clock, Multiplayer), ST-166 p. 24-25 (commandes), ST-081 p. 32-35 (commandes/données), ST-162-R1 p. 13 (PCLRMEM) et p. 35/43 (PER_Init 6 args vs BUP_Init 3 args).
- **IMPACT** : voir HLE-03a/03c, HLE-05a/c, HLE-02d, HLE-06b ; globalement moyen pour l’audio et les menus, faible pour le lancement des jeux standards.
- **CORRECTION** : voir les défauts liés ; renommer PER/BUP, ajouter PCLRMEM/commandes/lecteur. Effort L (ensemble). Test : `saturn_hle`, `saturn_hle_services`, `saturn_mix`.
- **RISQUE** : moyen/élevé sur TAS/audio HLE si le comportement change.

**13-12 — Horloge PAL non ralentie (mêmes cycles/ligne qu'en NTSC, pas de 26,6875/28,4375 MHz, ~0,7 % d'écart)**  
- **VERDICT : CONFIRMÉ pour l'absence de ralentissement PAL ; magnitude corrigée (~0,16 % sur l'horloge implicite à 50 Hz, ~0,54 à 0,7 % sur le ratio son/CD relativement au PAL réel), voir 12-01b** 
- **PREUVE CODE** : `saturn_devices.c:12-15,30-33` ; `saturn_m68k.c:354-357` (ratio NTSC) ; aucun test PAL de fréquence (`saturn_hblank` ne vérifie que 1708/1820 et 263×1820=478660).
- **PREUVE DOC** : ST-169 p. 3 (fréquences PAL/NTSC) ; ST-013 p. 37 (idem VDP) ; ST-058 p. 15-16 (313 lignes PAL).
- **IMPACT** : faible/moyen (dérive lente des timers/musique en PAL, ~0,5 %).
- **CORRECTION** : implémenter un mode PAL réel (cycles/ligne et ratio son/CD, ou documenter le choix de cadence), effort L ; test : mesurer les fréquences PAL.
- **RISQUE** : élevé sur TAS PAL ; séparer du mode NTSC.

**13-13 — Cartes/cartouches non modélisées : ROM CS0 absente, mode 8 Mbit absent, restrictions DMA/burst et attentes A-bus ST-TECH-47 non appliquées**  
- **VERDICT : CONFIRMÉ** (voir CART-02a/c/d, CART-03a ; le point « écritures SCU DMA acceptées » est réfuté en CART-02d : elles sont rejetées, c’est la lecture SCU DMA qui manque)
- **PREUVE CODE** : `saturn_bus.c:60-66` (pas de CS0 ROM), `saturn.h:13-14`/`saturn_bus.c:62,251` (4 Mio/ID 5C seulement), `sh2.c:619-632` (pas de coût A-bus cart), `saturn_devices.c:298-308` (DMA SCU sans carte) ; voir citations détaillées aux défauts CART.
- **PREUVE DOC** : ST-TECH-46 §1-6 (CS0, ID `SEGASATURN DATA `, checksum, ASR0) ; ST-TECH-47 §1-9 (8 Mbit/32 Mbit, ID 5Ah/5Ch, init `$257EFFFE`, ASR/AREF, vitesses, DMA/burst).
- **IMPACT** : moyen/faible (jeux sur cartouche ROM ou cartouche RAM 1 Mio non couverts ; jeux 4 Mio fonctionnels mais sans ralentissement fidèle ni SCU DMA lecture). 
- **CORRECTION** : voir CART-02a/c/d et CART-03a ; effort L pour l’ensemble. Test : `saturn_native`, `saturn_bus` + nouveaux tests mode 8 Mbit/CS0/SCU DMA.
- **RISQUE** : moyen ; options désactivées par défaut pour ne pas changer les jeux existants.

### 13.3 Extensions d'émulateur hors documentation Sega

**13-14 — Présentation vidéo (`SATURN_SCALE/WIDE/FILTER/AA/CRT/MESH/ROTATION/UPSCALE/RASTER/SMOOTH/DEINTERLACE`)**  
- **VERDICT : SANS OBJET** (extensions hors documentation Sega, n’altèrent pas l’état émulé, seulement l’image affichée)
- **PREUVE CODE** : `video/saturn_vulkan.c:618-690,780-805` ; `saturn_present.c:30-40,120-162` ; `saturn_smooth.h:1-322` ; valeurs par défaut `wanted_scale` 4 ou ×2, `wanted_smooth` « 1 », `SATURN_WIDE` window etc. ; image « comme la console » : `SATURN_SMOOTH=0`, `SATURN_SCALE=1`, `SATURN_WIDE=0`, `SATURN_CRT=0`, `SATURN_AA=0`, sans `SATURN_DEINTERLACE`.
- **PREUVE DOC** : aucune spécification Sega (ST-013/ST-058) ne décrit ces traitements de l’hôte ; confirmation par absence dans les manuels.
- **IMPACT** : nul sur le jeu émulé ; visuel seulement (par défaut l’image peut être agrandie/interpolée/étendue 16:9 par rapport à la sortie 4:3 native).
- **CORRECTION** : aucune (options documentées) ; test : `saturn_smooth`, `saturn_vulkan`, `saturn_deinterlace`.
- **RISQUE** : nul (config joueur).

**13-15 — Performances et confort (`SATURN_OVERCLOCK/PORT_PACE`, `SATURN_CD_SPEED`, `SATURN_CLOCK_WAIT`, `DEEPEEL_HLE_MPEG`, `DEEPEEL_SAT_AREA`, `DEEPEEL_SAT_CART=backup`, `SATURN_HBLANK_EVERY_LINE`)**  
- **VERDICT : SANS OBJET** (options de joueur/TAS hors doc ; noter que `SATURN_OVERCLOCK` et `SATURN_CD_SPEED`/`SATURN_HBLANK_EVERY_LINE` sont visibles par le jeu si activés, donc à ne pas confondre avec la fidélité par défaut)
- **PREUVE CODE** : `saturn_port_core.h:495-525,995-1000` (`SATURN_OVERCLOCK` 100-1000 %, budget VDP1/SH-2) ; `saturn_cd.c:51-65` (`SATURN_CD_SPEED=2..64`, accélère données/seek/fins sans musique) ; `saturn_hle_core.c:143-144` (`SATURN_CLOCK_WAIT`, `DEEPEEL_HLE_MPEG`) ; `saturn_devices.c:55-57,1046-1048` (`SATURN_HBLANK_EVERY_LINE`, `DEEPEEL_SAT_AREA`) ; `saturn_bus.c:198-206` (`DEEPEEL_SAT_CART`).
- **PREUVE DOC** : aucune spécification Sega pour ces variables d’environnement ; les comportements par défaut (sans variables) restent ceux des sections précédentes.
- **IMPACT** : nul par défaut ; élevé si activé (`SATURN_OVERCLOCK` accélère le jeu au-delà du matériel ; `SATURN_CD_SPEED` raccourcit les chargements ; `SATURN_HBLANK_EVERY_LINE` ajoute 39 IRQ HBlank/trame).
- **CORRECTION** : aucune (options explicites) ; documenter clairement les valeurs par défaut. Test : `saturn_overclock`, `saturn_cd_speed_1/8`, `saturn_hle_services` (clock_change).
- **RISQUE** : nul hors options ; TAS si un film est enregistré avec options actives (le dépôt doit refuser/rappeler les options).

**13-16 — Diagnostics (`DEEPEEL_SAT_*`, `DEEPEEL_HLELOG`, `SATURN_DEVICE_PROFILE`, `DEEPEEL_SAT_POKE/RAMDUMP/FORCE_DISPLAY`)**  
- **VERDICT : SANS OBJET** (journalisation/outils de mise au point ; hors doc ; sans effet sur l’état émulé sauf les 3 outils de modification explicite)
- **PREUVE CODE** : `getenv("DEEPEEL_SAT_...")` dans `saturn_devices.c`, `saturn_cd.c`, `saturn_scudsp.c`, `saturn_vdp.c`, `saturn_m68k.c`, `saturn_hle_*.c` ; `DEEPEEL_SAT_POKE/RAMDUMP/FORCE_DISPLAY` implémentés dans `saturn_devices.c:frame_end` (autour de `l.910-960`).
- **PREUVE DOC** : aucune doc Sega ; variables propres au dépôt.
- **IMPACT** : nul par défaut ; `POKE/RAMDUMP/FORCE_DISPLAY` modifient explicitement l’état pour le debug (usage manuel/test).
- **CORRECTION** : aucune ; test : vérifier qu’aucun `DEEPEEL_*` n’est lu sans être documenté (doc dépôt).
- **RISQUE** : nul par défaut.

---

## Décompte des verdicts


**Total : 127 défauts élémentaires examinés.**

| Section | Total | CONFIRMÉ | RÉFUTÉ | INCERTAIN | SANS OBJET |
|---|---:|---:|---:|---:|---:|
| 8 — SCSP | 22 | 12 | 3 | 5 | 2 |
| 9 — 68000 son | 22 | 11 | 2 | 4 | 5 |
| 10 — BIOS émulé (HLE) | 23 | 13 | 3 | 4 | 3 |
| 11 — Sauvegarde et cartouches (BUP/CART) | 19 | 8 | 3 | 0 | 8 |
| 12 — Horloges et vidéo | 20 | 10 | 4 | 1 | 5 |
| 13 — Écarts volontaires | 21 | 6 | 2 | 1 | 12 |
| **Total** | **127** | **60** | **17** | **15** | **35** |

### Points saillants de la contre-vérification

- **RÉFUTÉ (erreurs de l'audit)** : largeur HRESO/640 à 455 points (ST-013 p. 37 montre 640 à 26,8426 MHz comme 320 ; le code est juste) ; fusion SCILV des sources 8-10 sur le bit 7 (spécifiée par ST-077 p. 98, pas un raccourci Saturnus) ; `mdec_ct` (pointeur tournant TEMP documenté p. 107, pas un MDEC non initialisé) ; `TIMA=FF` à 256 échantillons (le code donne 1 tick) ; ratio sonore 26.84659 (les constantes donnent 26.8741 exactement) ; RESET « NOP de 4 cycles » (132 cycles dans `m68k_time.h:152`) ; « SCSP non réinitialisée par SNDON/SNDOFF » (SNDON/SNDOFF ne concernent que le CPU son) ; `BUP_UNFORMAT` jamais renvoyé (le chemin existe avec une NVRAM effacée, `saturn_hle_bup.c:234`) ; lecture IP « limitée » aux 16 secteurs/premier fichier (limites ST-040) ; temps CD HLE « mesurés par `cd_wait` » (simple cadence de polling, le temps vient du bloc CD) ; « largeur 352/640 fausse » ; « écritures SCU DMA acceptées » vers la RAM cart (elles sont rejetées ; c'est la lecture SCU DMA qui manque) ; « code périphérique W non vérifié » (règle d'édition, pas comportement Boot ROM) ; « PER_Init réaffecté » (signature de `$7D600` = `BUP_Init`, libellé probablement faux) ; `$374` != `SYS_PCLRMEM` prouvé.
- **DÉFAUTS OMIS PAR L'AUDIT (CONFIRMÉS)** : **ISEL/IMXL décalé d'un bit** (`saturn_m68k.c:308-310`) — décodage erroné des bits 6..3 (ISEL) et 2..0 (IMXL) de ST-077 p. 25, les tests écrivent l'encodage faux (`$6F`/`$7F`) ; **MCIPD bit 5 cassé côté 68000** (`saturn_m68k.c:79-81`, écrit dans l'octet bas au lieu du haut) ; **écritures SH-2 des registres d'interruption SCSP non filtrées** (`sh2.c:1245-1250`) ; **NMI absent du `SYS_CHGSYSCK` HLE** (CKCHG écrasé par commande 0 avant le service, `saturn_hle_sys.c:101-114`) et test `clock_change` qui ne vérifie pas le NMI ; **lecture SCU DMA de la RAM cart refusée** alors que ST-TECH-47 §7 l'autorise.
- **CONFIRMÉS MAJEURS** : ISEL/IMXL (impact élevé/moyen sur le DSP), interruption de timer SCSP décalée d'un tick, MCIPD bit5, reset partiel incomplet de la bascule d'horloge (FRT/SCI/VDP1/VRAM/SCSP), durée 50 ms au lieu de 100-110 ms, commandes son HLE manquantes (surtout `0D`), `SYS_PCLRMEM` absent, cartouche 8 Mbit/ID `5Ah` absente, vitesse A-bus cart non ralentie, ROM CS0 absente, sécurité disque non vérifiée, ODD figé à 1 en entrelacement.
