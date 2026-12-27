> Contre-vérification par DeepSeek (27/12/2026), **non contrôlée ligne à ligne** : revérifier avant d'agir.
> Les phrases des manuels sont tronquées (dépôt public) ; voir le document et la page cités.

# Contre-vérification de l'audit de fidélité Saturn — sections 3 à 7

Objet : tenter de **réfuter** chaque écart « partiel », « divergent », « absent » ou « non vérifiable » de `memscan/docs/platform/saturn/FIDELITE.fr.md` (§3 SH-2, §4 carte mémoire et bus, §5 SCU, §6 SMPC, §7 bloc CD), en confrontant le code de `m0boy/targets/saturn/runtime`, `memscan/src/mach/saturn_*` et les manuels Sega de `sega-docs-txt`.

Méthode : chaque entrée de l'audit est découpée en défauts élémentaires numérotés. Un défaut n'est retenu que si l'on a une preuve code (fichier:ligne + lignes recopiées) **et** une preuve doc (manuel, page/paragraphe, phrase exacte). Sans l'une des deux, le verdict est `INCERTAIN`. `SANS OBJET` est réservé aux choix d'implémentation ou au matériel de développement, pas à un écart documenté. Les écarts volontaires (mesures Saturnus/Ymir/Yabause) sont signalés dans `RISQUE`.

Aucun code n'a été modifié ; aucun jeu, BIOS ni fenêtre n'a été lancé. Les citations de code sont copiées telles quelles, avec leurs numéros de ligne.

---

## 3. SH-2 maître et esclave

### 3.1 Jeu d'instructions — entrée « Instructions et cas limites » (audit : partiel)

#### SH2-01a — Saturation MAC.L en débordement négatif « suspecte » (audit : à vérifier)
- **VERDICT : RÉFUTÉ**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/sh2.c:1338-1373`, fonction `multiply_accumulate` :
  ```c
  1363    uint64_t sum = (((uint64_t)c->mach << 32) | c->macl) + (uint64_t)product;
  1364    // MAC.L with S saturates the 64-bit accumulator to 48 bits (Mednafen: by the operands' sign); MACH keeps all 32 bits
  1365    if (width == 4 && (c->sr & S_BIT) && sum > UINT64_C(0x00007fffffffffff) && sum < UINT64_C(0xffff800000000000))
  1366        sum = ((a ^ b) < 0) ? UINT64_C(0xffff800000000000) : UINT64_C(0x00007fffffffffff);
  1367    c->mach = (uint32_t)(sum >> 32);
  1368    c->macl = (uint32_t)sum;
  ```
  `sum` est un `uint64_t` : la plage valide d'un accumulateur signé 48 bits est `[0, 0x00007FFFFFFFFFFF] ∪ [0xFFFF800000000000, 0xFFFFFFFFFFFFFFFF]`. La condition `sum > 0x00007FFFFFFFFFFF && sum < 0xFFFF800000000000` couvre donc exactement **les deux** débordements, positif et négatif. Le test de signe `(a ^ b) < 0` donne le signe du produit ; comme l'accumulateur précédent est borné à 48 bits, tout débordement est nécessairement dominé par le produit et a le signe du produit.
- **PREUVE DOC** : `h12p0.txt`, §6.29 MAC.L p. 105-106 : « When the S bit is set to 1, addition to the MAC register is […]»
- **IMPACT** : nul (le code est conforme sur ce point).
- **CORRECTION** : aucune correction fonctionnelle ; ajouter un test ciblé MAC.L S=1 négatif/positif dans `memscan/tests/test_sh2_isa.c` (effort S), dépendances aucune.
- **RISQUE** : aucun pour la synchronisation ; si l'on touchait à cette condition, on casserait les calculs saturés des jeux et les films TAS.

#### SH2-01b — Erreur d'adresse sur accès non aligné : PC sauvegardé = instruction fautive au lieu de l'instruction suivante
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/sh2.c:390-410` et `1883-1891` :
  ```c
  394    if (getenv("DEEPEEL_SAT_ADDRERRDBG"))
  ...
  404    *addr &= ~(uint32_t)(width - 1);
  405    if (!s->sh->cpu.addr_err_pending) {
  406        s->sh->cpu.addr_err_pending = 1;
  407        s->sh->cpu.addr_err_pc = s->sh->cpu.pc;
  408    }
  ...
  1883    if (c->addr_err_pending) {   // CPU address error (vector 9): higher priority than any interrupt, like Saturnus
  ...
  1888        push(s, c->addr_err_pc);   // the faulting instruction: the handler either repairs or resumes past it
  ```
  L'accès non aligné est **exécuté** (adresse alignée par masquage des bits bas), puis l'exception est levée au début du pas suivant avec `addr_err_pc` = PC de l'instruction fautive. Le commentaire du code admet le choix « handler either repairs or resumes past it ».
- **PREUVE DOC** : `sh7604.txt`, §4.3.2 p. 72 : « When an address error occurs, address error exception handl […]» De même tableau 4.11 p. 76 : « Address error — SP → Address of instruction after executed instruction ».
- **IMPACT** : moyen à élevé pour les jeux/utilitaires qui utilisent volontairement une exception d'adresse (sonde mémoire, gestion d'erreur, débogage) ; un `RTE` revient sur l'instruction fautive et boucle indéfiniment sur la même faute, avec en plus les effets de bord de l'accès masqué déjà appliqués.
- **CORRECTION** : dans `sh2.c` (`bus_misaligned` / `step_body`), mémoriser `next` (PC de l'instruction suivante) et ne pas appliquer l'accès ou au minimum sauvegarder le PC suivant conformément à §4.3.2 ; effort M, dépendance : sémantique fine des accès mémoire (TAS, MAC, pré-décrément). Test à écrire : `saturn_address_error_test` vérifiant PC empilé, absence de rejeu par RTE, et accès mémoire non effectué ; risque de régressions sur les chemins rapides et sur les traces de synchronisation (les jeux normaux ne déclenchent pas d'erreur d'adresse, mais le code de protection peut compter sur le vecteur 9).

#### SH2-01c — Masque d'interruption I3-I0 modifié à 0xF lors de l'erreur d'adresse
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/sh2.c:1883-1892` :
  ```c
  1886        push(s, c->sr);
  1887        push(s, c->addr_err_pc);
  1888        c->addr_err_pending = 0;
  1889        c->pending_load = 0;
  1890        c->sr |= 0xf0u;
  1891        c->pc = read_bus(s, c->vbr + 9 * 4, 4);
  ```
- **PREUVE DOC** : `sh7604.txt`, §4.1.2 p. 66 : « For interrupt exception handling, the interrupt priority le […]»
- **IMPACT** : faible à moyen ; un gestionnaire d'erreur d'adresse qui réactive les interruptions par `LDC` ou qui compte sur le niveau conservé voit un masquage inattendu (toutes interruptions bloquées pendant le handler).
- **CORRECTION** : retirer `c->sr |= 0xf0u;` du chemin `addr_err_pending` ; effort S ; test : vérifier `SR` empilé et `SR` courant après exception d'adresse.
- **RISQUE** : faible ; les jeux ne dépendent normalement pas de ce chemin, mais les tests de synchronisation pourraient avoir enregistré le masque actuel.

#### SH2-01d — Erreur d'adresse DMAC : arrêt du CPU au lieu du vecteur 10 / bit AE
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/sh2.c:390-397` :
  ```c
  390    if (s->in_dmac) {
  391        s->sh->cpu.stop = SATURN_ADDRESS_ERROR;
  392        return 1;
  393    }
  ```
  Aucun vecteur 10, aucun `DMAOR.AE` n'est posé ; `SATURN_ADDRESS_ERROR` est un arrêt du CPU (voir `saturn_stop_name`, `saturn_bus.c:612`). Le commentaire `sh2.c:1150` confirme : « the DMA address error is its own exception, not modelled yet ».
- **PREUVE DOC** : `sh7604.txt`, tableau 4.3 p. 67 : « DMA address error — 10 — H'00000028–H'0000002B » ; §9.2.4 p. 243 (DMAOR bit 2 AE) : « This flag indicates that an address error has occurred in t […]» ; §9.3.8 p. 283 : « When an NMI interrupt or DMAC address error occurs and the […]»
- **IMPACT** : faible à moyen (erreur de programmation DMAC rare dans les jeux ; un jeu qui la sonde ou un outil de dev s'arrête au lieu d'appeler le vecteur 10).
- **CORRECTION** : dans `sh2.c` (`bus_misaligned`/`dmac_step_unit`), poser `DMAOR.AE`, arrêter les canaux, lever l'exception vecteur 10 (sans empiler PC d'instruction CPU) et définir le vecteur 10 via `VBR+10*4` ; effort M ; dépendance : modèle d'exceptions (SH2-04d/e) ; test : DMAC non aligné, vérifier AE, arrêt des canaux et exception.
- **RISQUE** : faible ; changer le comportement d'arrêt peut modifier les traces de tests existants qui attendent `stop` (rare).

**Note SH2-01e — TAS.B / MOV signé / DIV1 / accès non aligné : pas d'autre écart retenu**
- L'audit donne ces points conformes ; vérification rapide : `sh2.c:1387-1395` (TAS.B non caché : `bus_uncached_read = 1; read_bus(...); write_bus(... value | 0x80)`), `sh2.c:1495-1512` (MOV signé), `sh2.c:1318-1336` (DIV1). Aucun écart supplémentaire documenté n'a été trouvé ici ; **pas de défaut à comptabiliser** (voir toutefois SH2-04d/e pour l'exception d'adresse au fetch et SH2-01d pour le DMAC).

---

### 3.2 Cycles et pipeline — entrée « Cycles par instruction et pipeline » (audit : partiel)

#### SH2-02a — Pipeline SH7604 5 étages remplacé par un modèle d'états + bus
- **VERDICT : SANS OBJET** (choix d'implémentation tant que les états visibles et les dépendances sont respectés ; l'audit ne démontre pas d'écart de coût sur un cas documenté).
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/sh2.c:124-162` définit les profils `SAT_COMPAT_PROFILE` et les états de branchement ; `sh2.c:1975-1985` documente la file de pipeline multiplieur ; `sh2.c:1840-1995` gère fetch wait, `MA_until`, interlock. Les coûts de base (1 état, MUL/DMUL/MAC 2-4, branches 2+slot, TRAPA, RTE) sont implémentés par `saturn_decode`/`step_body`.
- **PREUVE DOC** : `sh7604.txt`, §2.3.1 et tableau 2.7 p. 29-43 (colonnes « Execution States ») : la doc décrit le pipeline interne mais ne spécifie pas un modèle observable au-delà des états, de l'interlock load-use et des accès mémoire. Les tables 2.13–2.17 p. 35-41 donnent les états minimaux (BRA 2, RTE 4, TRAPA 8…).
- **IMPACT** : faible en soi (écarts de cycles fins possibles sur du code très sensible au pipeline) ; le modèle est explicitement calibré sur Saturnus/Ymir/Yabause (`sh2.c:193-250`, `memscan/docs/platform/saturn/cpu/SH2.md`).
- **CORRECTION** : aucune nécessaire pour la fidélité documentaire ; si l'on veut la fidélité cycle par cycle de sh7604, il faudrait un modèle à 5 étages et une table de contention complète (effort L, risque élevé pour les films TAS). Test à écrire : comparer `test_sh2_timing` aux valeurs de table 2.7 pour chaque opcode, en documentant les écarts assumés du profil 0.
- **RISQUE** : le choix du profil 0 (`hardware`) est déjà une convention de compatibilité ; toute modification des coûts casse les références de synchronisation des films et les tests `saturn_timing`/`saturn_traces`.

#### SH2-02b — Réponse aux interruptions : 5 états et capture pipeline « approchés »
- **VERDICT : INCERTAIN**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/sh2.c:1781-1826` (`sh2_exception_entry`) compte 1 état avant push SR, 2 avant push PC, 4 avant lecture vecteur, puis deux fetchs avec attente `ma_until` ; `sh2.c:1894-1924` accepte l'IRQ avant décodage et met à jour `irq_pipe`. `saturn_irq_ready` (`saturn_devices.c:240-258`) applique masque SR et IMS.
- **PREUVE DOC** : `sh7604.txt`, §5.5 p. 100, tableau 5.8 : « Time from interrupt exception handling (SR and PC saves and […]», total minimum 10 (NMI) / 13 (périphérique/IRL), et §5.4.1 p. 97 : détection « when it decodes the next instruction ». Le modèle de code s'inspire de Saturnus (`PSEUDO_EPENDING`, commentaire `sh2.c:1781-1783`) et ne teste pas directement ces 10/13 états.
- **IMPACT** : faible à moyen sur des boucles de comptage d'IRQ très serrées ; pas de preuve d'écart concret sans mesure.
- **CORRECTION** : écrire un test de latence d'IRQ (NMI, FRT, SCU VBlank) comptant les cycles entre l'événement et la première instruction du handler, comparé à `5+m1+m2+m3` et au minimum 10/13 ; effort S/M, dépendance : modèle bus ; corriger `sh2_exception_entry` si écart avéré.
- **RISQUE** : modifier les délais d'exception décale toutes les IRQ et les films TAS ; ne corriger qu'après mesure.

---

### 3.3 Cache — entrée « Cache SH7604 » (audit : partiel/divergent)

#### SH2-03a — Le fetch d'instruction n'utilise pas le cache ; ID sans effet ; lignes d'instruction jamais remplies par le fetch
- **VERDICT : CONFIRMÉ** (écart à la doc, volontaire et documenté côté Saturnus)
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/sh2.c:1590-1604`, fonction `fetch` :
  ```c
  1590    // Instruction fetches bypass the cache model, as Saturnus does without
  1591    // SH7095_EMULATE_ICACHE; the cache data array stays available as game RAM.
  ...
  1604    *op = ((uint16_t)hi << 8) | lo;
  ```
  `fetch` lit directement la WRAM (`ram[0]`, `ram[1]`) ou `saturn_peek` ; il n'appelle jamais `cache_read`. Seul `read_bus` appelle `cache_read(..., 0)` (`sh2.c:900`) pour les lectures de données. `ccr & 0x02` (ID) n'est jamais testé dans `cache_read`/`step_body`.
- **PREUVE DOC** : `sh7604.txt`, §8.2 p. 215 : « Bit 1—Instruction Replacement Disable (ID): ID is the bit f […]» ; §8.4.1 p. 216-218 décrit remplissage de ligne lors d'un « Instruction fetch » ; §8.4.6 p. 224 : « When the cache is enabled, instruction reads are performed […]»
- **IMPACT** : faible à moyen ; comportement sémantique souvent équivalent, mais le timing des boucles exécutées depuis le cache diffère, et un code qui s'auto-modifie sans purge (ou qui utilise ID) ne voit pas l'effet attendu. Le cache reste exploitable comme RAM par les jeux (tableau direct), donc les jeux qui l'utilisent comme RAM ne cassent pas.
- **CORRECTION** : ajouter un `cache_read(..., 1)` pour les fetchs cacheables avec respect de `CE`, `ID`, `TW`, `OD`, `CP`, et invalider/remplir les lignes ; effort L, dépendance : modèle de bus/cache et `SH2.md` ; test : `saturn_cache` étendu (fetch répété, ID=1, auto-modification + purge), comparaison à Saturnus avec `SH7095_EMULATE_ICACHE`. **Écart volontaire** : le commentaire cite Saturnus sans ICACHE pour la compatibilité TAS (§13.1) ; le corriger suppose un profil dédié ou un réglage, sinon les films TAS peuvent diverger de cycle.
- **RISQUE** : élevé pour la synchronisation (tous les jeux passent par le fetch), et risque de casser l'usage du cache comme RAM si TW/direct array mal articulés ; ne pas activer par défaut sans profil de compatibilité.

#### SH2-03b — Fenêtres directes du cache : alias de régions réservées acceptés (0x80000000/0xA0000000)
- **VERDICT : CONFIRMÉ** (défaut supplémentaire non relevé par l'audit)
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/sh2.c:788-835` (`direct_cache_read`) et `843-878` (`direct_cache_write`) :
  ```c
  791    if (s->bus_cache && !s->in_dmac && region >= 2 && region <= 6) {
  ...
  800    if (region == 4 || region == 6) {
  ...
  817    if (region == 2 || region == 5) {
  ```
  `region = addr >> 29` : les régions 4 (`0x80000000`) et 5 (`0xA0000000`) sont traitées respectivement comme tableau de données et purge associative, alors que la doc ne définit que 2 (0x40000000), 3 (0x60000000) et 6 (0xC0000000).
- **PREUVE DOC** : `sh7604.txt`, tableau 8.2 p. 216 : « 010 Associative purge area — Cache line of the specified ad […]» ; tableau 7.3 p. 135 : `H'48000000 to H'5FFFFFFF Reserved`, `H'80000000 to H'BFFFFFFF Reserved`.
- **IMPACT** : nul à faible (adresses réservées normalement jamais utilisées ; impact seulement sur code de test/debug ou jeu fautif).
- **CORRECTION** : restreindre les tests à `region == 2` (purge), `region == 3` (tableau d'adresses), `region == 6` (tableau de données) ; effort S ; test : accès 0xA0000000/0x80000000 ne doit pas toucher le cache (ou retourner une erreur d'adresse selon §4.3.1) ; dépendance : choix d'émulation de zone réservée.
- **RISQUE** : faible ; si Saturnus/Yabause acceptent les alias et qu'un film TAS ou test existant en dépend, la modification doit être vérifiée sur `saturn_cache`.

---

### 3.4 INTC et exceptions — entrées « INTC » (partiel), « Exceptions » (divergent), « Réinitialisation » (conforme avec réserve)

#### SH2-04a — IRL3-0 / ICR non modélisés, y compris les interruptions HBlank/VBlank de l'esclave (IRL2/IRL6)
- **VERDICT : CONFIRMÉ** (et l'impact de l'audit est sous-estimé pour l'esclave)
- **PREUVE CODE** : aucune occurrence de `IRL`, `ICR`, `VECMD` dans `m0boy/targets/saturn/runtime/*.c` (grep vide) ; `saturn_devices.c:216-238` ne connaît que les sources internes SCU (`levels[]`, `saturn_irq_vector`) et les sources on-chip ; `saturn_irq_ready` (`saturn_devices.c:240-263`) ne consulte que `irq_pending`/`scu_isource`, pas un niveau IRL externe. `saturn_devices.c:673-675` ne pose NMI que pour CKCHG.
- **PREUVE DOC** : `sh7604.txt`, §5.2.3 p. 82-83 : « IRL interrupts are requested by input from pins IRL3–IRL0. […]» ; §5.3.8/ICR p. 95-96 : « Bit 0—IRL Interrupt Vector Mode Select (VECMD) ». Pour la Saturn : `Sattechs.txt`, « Using Dual CPUs on the SEGA SATURN », §2.3 p. 2 : « Unlike the master CPU, slave CPU interrupts are not set fro […]»
- **IMPACT** : moyen à élevé pour les jeux qui utilisent le SH-2 esclave et ses interruptions VBlank/HBlank (calculs parallèles synchronisés, double CPU) ; les jeux qui n'utilisent que l'esclave en polling ou en FRT ne sont pas concernés. Les IRL externes pures restent rares sur Saturn.
- **CORRECTION** : modéliser le vecteur IRL (VECMD, priorités 1-15, vecteurs 64-71), câbler VBlank/HBlank de l'esclave sur IRL6/IRL2 (et le masque SR de l'esclave), et NMI/ICR ; effort M, dépendance : modèle d'exception et timing IRQ ; test : `saturn_slave_irq_test` vérifiant vecteurs 65/67 et niveaux, plus ICR.VECMD.
- **RISQUE** : modifier l'acceptation d'IRQ sur l'esclave change son ordonnancement et donc des traces existantes (`saturn_slave`, films TAS) ; cette fonctionnalité n'est pas un écart volontaire saturnus, c'est une absence.

#### SH2-04b — Niveau/vecteur SCI et DIVU non décodés (IPRA bits 15-12, IPRB bits 15-12, VCRDIV)
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/saturn.h:615` : `enum { SATURN_IRQ_COUNT = 13, ... SATURN_IRQ_FRT_ICI = 16, ... }` ; aucune source DIVU/SCI. `saturn_devices.c:220-223` ne lit que IPRB haut = FRT (onchip[0x60]&15), IPRA WDT/DMAC ; `saturn_irq_vector` n'a pas de cas DIVU (VCRDIV `$FFFFFF0C`) ni SCI (VCRA/VCRB). Voir aussi SH2-05a.
- **PREUVE DOC** : `sh7604.txt`, §5.2.4 p. 85 : « On-chip peripheral module interrupts are interrupts generat […]» ; §5.3.1 p. 88-89 : IPRA bits 15-12 DIVU ; §5.3.2 p. 90 : IPRB bits 15-12 SCI ; §5.2.5 p. 87-88 table 5.4 (DIVU OVFI vecteur réglé par VCRDIV, SCI ERI/RXI/TXI/TEI).
- **IMPACT** : faible à moyen ; DIVU OVFI rarement utilisé, SCI réservé au debug sur Saturn ; un jeu qui attend l'IRQ DIVU reste bloqué.
- **CORRECTION** : ajouter sources DIVU/SCI dans l'énumération et le calcul de niveau/vecteur, décoder IPRA/IPRB bits hauts et VCRDIV/VCRA/VCRB ; effort M, dépendance : SH2-05a et SCI (SH2-10a) ; test : division en débordement avec OVFIE=1, vérification vector/level.
- **RISQUE** : faible en jeu standard ; modifier la priorité des sources on-chip peut décaler des traces de tests d'IRQ.

#### SH2-04c — Vecteur d'interruption compare-match BSC absent
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_devices.c:216-238` n'a aucune source BSC/REF ; `saturn.h:615` pas de source BSC ; BSC lui-même absent (SH2-09a). Le registre VCRWDT (`$FFFFFE84?`/onchip[0xe4]) n'est lu que pour WDT (`saturn_devices.c:234`) sans les bits bas BCMV.
- **PREUVE DOC** : `sh7604.txt`, §5.2.5 p. 88 tableau 5.4 : « REF*3 CMI — IPRA (7–4) — 0 — 0–127*2 » ; §5.3.4 p. 94 : « Vector number setting register WDT […] Bits 6 to 0—Bus Stat […]».
- **IMPACT** : faible à nul en jeu (refresh/comparateur de la BSC non utilisé par les jeux Saturn standards, la mémoire externe étant gérée par la SCU).
- **CORRECTION** : implémenter RTCSR/RTCNT/RTCOR et l'IRQ compare-match, ou à défaut documenter l'absence ; effort M/L, dépendance SH2-09a ; test : RTCNT=RTCOR, CMIE=1, vérifier vecteur VCRWDT.
- **RISQUE** : faible ; ne concernerait que code de test.

#### SH2-04d — Instruction illégale (vecteur 4) : arrêt du CPU au lieu de l'exception générale
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/sh2.c:2000` :
  ```c
  2000    case SATURN_INVALID: c->stop = SATURN_ILLEGAL; return 0;
  ```
  `SATURN_ILLEGAL` est un état d'arrêt (`saturn_bus.c:609`, `saturn_stop_name` = "illegal opcode"). Aucun push SR/PC, aucun vecteur `VBR + 4*4`.
- **PREUVE DOC** : `sh7604.txt`, §4.5.4 p. 75 : « When undefined code placed anywhere other than immediately […]» ; tableau 4.3 p. 67 : vecteur 4 = General illegal instruction.
- **IMPACT** : moyen ; la plupart des jeux n'exécutent pas d'opcode illégal, mais certains l'utilisent comme point d'arrêt/sonde ou pour détecter une architecture ; ils s'arrêtent au lieu d'appeler leur handler.
- **CORRECTION** : dans `step_body`/`decode`, remplacer l'arrêt par l'entrée d'exception (push SR, push PC de l'instruction illégale, lecture vecteur `vbr+4*4`, sans modifier I3-I0) ; effort S/M ; dépendance : exceptions (SH2-01b/c) ; test : opcode 0xFFFF ou 0x0000 vérifiant empilement et vecteur 4, plus opcode illégal dans slot → vecteur 6.
- **RISQUE** : faible ; modifier le comportement des opcodes invalides peut changer la fin de certains tests/ROMs qui attendaient l'arrêt (`saturn_*_stop`).

#### SH2-04e — Instruction illégale dans un slot / instruction de branche dans un slot : arrêt au lieu du vecteur 6
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/sh2.c:2078-2084` :
  ```c
  2084            if (saturn_decode(slot).kind != SATURN_SEQ) {
  2085                c->stop = SATURN_SLOT_ILLEGAL;
  2086                return 0;
  2087            }
  ```
  Tout slot non séquentiel (opcode illégal, mais aussi TRAPA, branche, RTE…) déclenche l'arrêt, alors que la doc distingue le slot illégal (vecteur 6) avec PC sauvegardé = adresse de destination du branchement.
- **PREUVE DOC** : `sh7604.txt`, §4.5.3 p. 74-75 : « If the instruction placed in the delay slot is undefined co […]» ; tableau 4.3 p. 67 vecteur 6.
- **IMPACT** : faible à moyen ; code auto-modifié/protection rare ; un code qui place volontairement une branche dans le slot s'arrête.
- **CORRECTION** : lors du décodage du slot, si `kind != SATURN_SEQ` (ou si l'instruction réécrit PC), lever vecteur 6 avec empilement SR et PC = cible du branchement retardé (ou PC+4+disp selon le cas) ; effort M, dépendance SH2-04d ; test : `bra` + slot `nop`/`trapa`/`bra`, vérifier vecteur 6 et PC empilé.
- **RISQUE** : faible ; synchronisation des rares jeux concernés à retester.

#### SH2-04f — Fetch sur adresse impaire ou depuis l'espace on-chip : arrêt au lieu du vecteur 9
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** :
  ```c
  m0boy/targets/saturn/runtime/sh2.c:1579    if (pc & 1) {
  1580        c->fault_opcode = 0;
  1581        c->stop = SATURN_ADDRESS_ERROR;
  1582        return 0;
  1583    }
  ...
  sh2.c:1603        c->stop = SATURN_BAD_FETCH;
  1604        return 0;
  ```
  Le fetch d'une adresse impaire (ou d'un espace non mappé/on-chip) arrête le CPU ; aucun empilement SR/PC ni vecteur 9. Le fetch sur module on-chip (`0xFFFFFE00-...`) est intercepté par la condition `p - SATURN_BIOS_STUB >= ...` → `SATURN_BAD_FETCH` (arrêt).
- **PREUVE DOC** : `sh7604.txt`, tableau 4.6 p. 71 : « Instruction fetched from odd address — Address error occurs […]» ; tableau 4.3 p. 67 : CPU address error vecteur 9 ; §4.3.2 p. 72 (PC sauvegardé = instruction à exécuter après la dernière exécutée).
- **IMPACT** : faible à moyen (saut impair volontaire/protection, image corrompue) ; le jeu s'arrête au lieu du handler.
- **CORRECTION** : sur fetch impair, lever vecteur 9 comme une exception d'adresse (PC empilé selon §4.3.2, sans exécution de l'instruction) ; pour fetch on-chip, même traitement ; ne pas confondre avec `SATURN_BAD_FETCH` réservé aux ROMs non chargées (choix d'outil). Effort S/M ; test dédié.
- **RISQUE** : faible ; les tests d'arrêt existants attendent peut-être `SATURN_ADDRESS_ERROR`/`BAD_FETCH`.

#### SH2-04g — Reset manuel non distingué (BSC/UBC/FMR à conserver)
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/saturn_bus.c:136-177` : `saturn_reset` fait `memset(&s->state, 0, ...)` sans paramètre de type de reset ; un seul chemin, aucun reset manuel ; il écrase BSC/UBC (de toute façon absents) et tout l'état.
- **PREUVE DOC** : `sh7604.txt`, §4.2.1 p. 69 tableau 4.5 : « Manual reset […] On-Chip Peripheral Modules: Initialized ex […]» ; §4.2.3 p. 70 : « Registers of all on-chip peripheral modules except the bus […]»
- **IMPACT** : faible (les jeux n'utilisent pas le reset manuel du SH7604 ; le reset système Saturn passe par le SMPC, absent pour SYSRES, cf. SMPC-01c) ; impact nulle tant que BSC/UBC sont absents.
- **CORRECTION** : ajouter un paramètre de type de reset (`power_on`/`manual`) qui préserve BSC/UBC/FMR ; effort S/M, dépendance SH2-09a/11a ; test : écrire BCR1 puis reset manuel et vérifier conservation.
- **RISQUE** : faible ; le reset actuel est utilisé partout (HLE, état), il ne faut pas changer le comportement du reset power-on.

#### SH2-04h — VBR initialisé à `0x06000000` (WRAM) au reset au lieu de `0x00000000`
- **VERDICT : CONFIRMÉ** (écart doc assumé par commentaire ; l'audit le classe « conforme » à tort)
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/saturn_bus.c:163` :
  ```c
  163    s->sh->cpu.vbr = 0x06000000u;   // the BIOS leaves VBR on the work RAM vector table that the disc fills
  ```
- **PREUVE DOC** : `sh7604.txt`, §4.2.2 p. 70 : « 3. The vector base register (VBR) is cleared to H'00000000 […]»
- **IMPACT** : nul en pratique avec un BIOS réel (le BIOS fixe lui-même VBR à WRAM ensuite), faible si le code émulateur saute directement au jeu en supposant VBR=WRAM (HLE/chargement direct) ; écart de fidélité au reset matériel.
- **CORRECTION** : mettre VBR=0 au reset matériel et laisser le BIOS/le chargeur fixer VBR=0x06000000 ; si le mode chargement direct en dépend, le faire dans `saturn_load`/HLE et documenter ; effort S ; test : vecteur 0/4 lus à l'adresse 0 après reset, VBR=0.
- **RISQUE** : moyen pour le HLE/chargement direct : les jeux chargés sans BIOS utilisent VBR=WRAM dès le départ (table de vecteurs remplie à `0x06000400` par le code de boot) ; changer sans adapter le HLE casserait les exceptions au démarrage.

---

### 3.5 DIVU et multiplieur — entrées « DIVU » et « Multiplieur » (audit : partiel)

#### SH2-05a — Interruption de débordement DIVU (OVFI) jamais levée
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/sh2.c:996-1041` (`divu_write`) pose bien `DVCR.OVF` (`chip32_set(s, 0x08, chip32(s, 0x08) | 1u)`) mais ne touche aucun `irq_pending` ; `saturn.h:615` n'a pas de source DIVU ; `saturn_devices.c:216-238` ne decode pas IPRA bits 15-12 ; `sh2.c` ne lit jamais `VCRDIV $FFFFFF0C`.
- **PREUVE DOC** : `sh7604.txt`, §10.3.3 p. 293 : « When an overflow occurs, the OVF bit is set and an overflow […]» ; §10.2.4 p. 291 : VCRDIV adresse `H'FFFFFF0C`, bits 6-0 = numéro de vecteur ; §5.3.1 p. 89 IPRA bits 15-12 = DIVUIP.
- **IMPACT** : faible (DIVU OVFI rarement utilisé en jeu) mais un logiciel qui attend l'interruption reste bloqué ; le flag OVF lui-même fonctionne.
- **CORRECTION** : ajouter une source IRQ DIVU (niveau IPRA[15:12], vecteur VCRDIV[6:0]) déclenchée quand `overflow && (DVCR & 2)` ; acquittement par écriture DVCR/lecture selon doc ; effort M, dépendance SH2-04b ; test : division par zéro avec OVFIE=1, vérifier vecteur/niveau et prise d'IRQ.
- **RISQUE** : faible ; modifier les sources on-chip peut changer l'ordre d'IRQ dans les tests existants si OVFIE est positionné par hasard.

#### SH2-05b — Résultat de débordement avec OVFIE=1 : algorithme `divu64_partial` suivi de Mednafen
- **VERDICT : INCERTAIN**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/sh2.c:986-994` (`divu64_partial`) et `1020-1030` :
  ```c
  986    // Mednafen DIVU64_Partial: the three division steps the divider performs before it flags an overflow
  ...
  1027            const uint64_t t = divu64_partial((uint64_t)dividend, (uint32_t)divisor);
  1028            h = (uint32_t)(t >> 32);
  1029            l = ovie ? (uint32_t)t : 0x7fffffffu + ...
  ```
  Ce calcul de résultat intermédiaire sur 3 pas est une approximation de la division matérielle ; le code la qualifie lui-même de « Mednafen ».
- **PREUVE DOC** : `sh7604.txt`, §10.3.3 p. 293 : « The operation will then end with the result after 6 cycles […]» et note tableau 10.2 p. 294 : « In division processing, the intermediate operation result i […]» La doc ne donne pas l'algorithme pas-à-pas des 3 cycles de division ; elle ne permet pas de confirmer ou infirmer `divu64_partial` sans mesure matérielle ou oracle.
- **IMPACT** : faible (dépend du timing de lecture des registres pendant les 6 cycles ; rare en jeu).
- **CORRECTION** : écrire un test comparant le résultat intermédiaire à un oracle matériel/Saturnus (ou à un modèle de la division binaire documentée dans un autre manuel Hitachi), puis corriger `divu64_partial` ; effort M, dépendance : oracle ; test ciblé de lecture pendant les 6 cycles.
- **RISQUE** : faible ; ne pas « corriger » sans oracle, car le manuel ne précise pas la valeur intermédiaire exacte.

#### SH2-05c — Cas `INT_MIN / -1` et quotient `2^31` : pas de débordement ni saturation, résultat `0x80000000`
- **VERDICT : CONFIRMÉ** (défaut supplémentaire non relevé par l'audit)
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/sh2.c:1004-1018` :
  ```c
  1004        } else if (divisor == -1 && (uint32_t)n == 0x80000000u) { h = 0; l = 0x80000000u; }
  ...
  1010            if (quotient == 2147483648ll && divisor < 0 && dividend % divisor == 0) skip = 1;   // exactly -(-2^31)
  1011            else if (quotient < -2147483647ll || quotient > 2147483647ll) overflow = 1;
  ```
  Dans les deux chemins, `overflow` reste à 0 et le quotient devient `0x80000000` (minimum signé) sans poser OVF. Or `+2^31` sort de la plage signée 32 bits.
- **PREUVE DOC** : `sh7604.txt`, §10.3.3 p. 293 : « When the results of operations exceed the ranges expressed […]»
- **IMPACT** : faible à moyen (cas limite rare mais utilisé dans des routines de division signée/ALG); en particulier un jeu qui divise `-2147483648` par `-1` ne voit pas OVF et lit `0x80000000` au lieu de `0x7FFFFFFF` + OVF.
- **CORRECTION** : supprimer les contournements `skip`/cas spécial (ou conserver le calcul quotient en 64 bits et détecter `quotient > INT32_MAX` aussi pour `+2^31`), poser OVF et saturer selon le signe du quotient (`>0` → `0x7FFFFFFF`, `<0` → `0x80000000`) ; effort S ; test : `INT_MIN/-1` et `INT64_MIN/-1`, lire DVDNTH/DVDNTL/DVCR.
- **RISQUE** : faible ; vérifier que C ne déclenche pas de UB (utiliser `int64_t`).

#### SH2-05d — Timings DIVU « conformes » : 39 cycles / 6 cycles (débordement)
- **VERDICT : INCERTAIN**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/sh2.c:1034-1039` :
  ```c
  1034    if (s->bus_cache) {
  1035        const unsigned cpu = s->state.in_slave ? 1 : 0;
  1036        s->state.divide_until[cpu] = reg == 0x04
  1037            ? s->sh->ma_until + (overflow ? 8u : 40u)
  1038            : cpu_now(s) + 1u + (overflow ? 6u : 39u);
  1039    }
  ```
  Le 64/32 utilise 39 et 6 plus un offset de `cpu_now+1`; le 32/32 utilise 40 et 8 depuis `ma_until`. Le test `test_saturn_cache.c:95-98` compare le code à lui-même (40/8), pas à la doc ; `test_sh2_divu.c` ne teste pas le timing.
- **PREUVE DOC** : `sh7604.txt`, §10.3.1 p. 292 et §10.3.2 p. 292-293 : « This unit finishes a single operation in 39 cycles (startin […]» ; §10.4.1 p. 293 : lecture bloquante pendant l'opération.
- **IMPACT** : faible (écarts de quelque cycles sur division, rarement critique) ; un jeu qui lit le résultat exactement après 39 cycles peut lire une valeur incomplète ou à jour trop tard.
- **CORRECTION** : ajouter un test de cycle réel (écrire DVSR/DVDNT/DVDNTL puis compter les états jusqu'à lecture non bloquante) contre 39/6 ; harmoniser 32/32 et 64/32 si écart confirmé ; effort S/M ; risque : synchronisation des boucles de timing contenant des divisions (films TAS) ; documenter si l'offset `ma_until`/`+1` compense le cycle d'écriture.
- **RISQUE** : ne pas modifier sans mesure ; les offsets `+1` et `40/8` sont probablement calés sur Saturnus.

**Note SH2-05e — « Saturation MAC.L négative suspecte » (doublon §3.1)**
- Le point est le même que SH2-01a, **RÉFUTÉ** (pas un second défaut) ; le calcul et la saturation 48 bits sont conformes à `h12p0.txt` §6.29 p. 105-106.

---

### 3.6 DMAC — entrée « DMAC 2 canaux » (audit : partiel)

#### SH2-06a — Mode de requête ignoré : DREQ externe et requête SCI ne bloquent pas ; tout canal activé démarre comme auto-request
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/sh2.c:1113-1128` :
  ```c
  1113    static void dmac_start(Saturn *s, unsigned ch) {
  ...
  1115        const uint32_t chcr = chip32(s, base + 12) & 0xffffu;
  1116        if ((chcr & 3u) != 1u || (chip32(s, 0xb0) & 7u) != 1u) return;   // DE, not TE; DME up, no NMIF/AE
  ```
  Aucun décodage des bits de mode de requête (AR/AM, RS via DRCR0/1), ni des pins DREQ/SCI ; dès que `DE=1, DME=1`, le canal démarre. Le commentaire `sh2.c:1057-1062` confirme « Not modelled: external requests, DMAOR.NMIF/AE handling, ro […]»
- **PREUVE DOC** : `sh7604.txt`, §9.1.1 p. 231-232 : « Transfer requests — External requests (from DREQ pins. DREQ […]» ; §9.3.2 p. 247-249 : modes module request/DREQ/auto-request selon CHCR0/1 et DRCR0/1 ; §9.2.4 p. 238-239 (AM, DS, DL, AR bits).
- **IMPACT** : faible à moyen ; les jeux Saturn utilisent surtout l'auto-request (DMA de travail), mais un pilote qui arme un canal DREQ/SCI voit le transfert partir immédiatement sans requête (ou ne pas attendre le périphérique), donc données corrompues / timing faux. Sur Saturn, DREQ/SCI sont surtout dev/cartdev, donc impact jeu limité.
- **CORRECTION** : décoder CHCR (AR/AM/DS/DL), DRCR0/1 (RS), ne lancer que sur requête pour les modes externes/SCI et sur auto-request pour AR=1 ; implémenter les pins DREQ/SCI et l'acquittement ; effort L, dépendance SCI et modèle temporel ; test : DREQ inactif ne transfère pas, front/level déclenche, SCI RXI/TXI.
- **RISQUE** : élevé pour le code qui arme un canal non auto et attend un transfert immédiat par erreur ; en jeu standard, vérifier les traces DMAC (`saturn_dmac`).

#### SH2-06b — Mode single address (`TA=1`) non modélisé
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `dmac_start` (`sh2.c:1113-1140`) ne lit jamais `chcr` bit3 TA ; `dmac_step_unit` (`sh2.c:1086-1111`) fait toujours une lecture source + écriture destination (double adresse). Aucune sortie DACK.
- **PREUVE DOC** : `sh7604.txt`, §9.2.4 p. 239 : « Bit 3—Transfer Address Mode Bit (TA): 0 Dual address mode ( […]» ; §9.3.4 p. 252-254 : en single address, source et destination sont externes, un seul cycle bus avec DACK.
- **IMPACT** : nul à faible en jeu Saturn (pas de périphérique DACK externe sur console standard) ; impact dev/cartdev.
- **CORRECTION** : implémenter le mode single (un cycle, DACK, sens AM, adresses SAR/DAR ignorées selon sens) ; effort M/L, dépendance SH2-06a et broches externes ; test sur périphérique DACK simulé ou marquer SANS OBJET pour console nue.
- **RISQUE** : faible.

#### SH2-06c — Mode burst (`TB=1`) non modélisé
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `dmac_start` ignore bit4 TB ; `dmac_step_unit` avance par unités selon un coût de bus (`cost`, `acc`) dans `saturn_dmac_advance` (`sh2.c:1143-1152`) : le modèle est un cycle-steal permanent ; aucune prise de bus exclusive jusqu'à TE.
- **PREUVE DOC** : `sh7604.txt`, §9.2.4 p. 239 : « Bit 4—Transfer Bus Mode Bit (TB): 0 Cycle-steal mode (Initial value), 1 Burst mode » ; §9.3.4 p. 255-256 : « In burst mode, once the DMAC gets the bus, the transfer con […]»
- **IMPACT** : faible à moyen ; un transfert burst attendu plus rapide/quasi bloquant pour le CPU prend le même temps que cycle-steal et laisse le CPU avancer ; impact sur timing des jeux qui utilisent burst (rare, surtout chargements).
- **CORRECTION** : décoder TB et réserver le bus (empêcher le CPU d'exécuter / bus_halt) jusqu'à TE, ou au moins accélérer sans contention ; effort M, dépendance modèle bus ; test : transfert burst bloque les pas CPU tant que TE=0.
- **RISQUE** : moyen ; changer le partage du bus modifie les traces de timing et les films.

#### SH2-06d — Priorité round-robin (`DMAOR.PR=1`) non modélisée
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `dmac_start` ne lit pas `PR` (bit 3 de DMAOR, `chip32(s,0xb0)`), `saturn_dmac_advance` (`sh2.c:1143-1152`) boucle toujours `for (ch = 0; ch < 2; ch++)` dans un ordre fixe canal 0 puis 1.
- **PREUVE DOC** : `sh7604.txt`, §9.2.6 p. 243 : « Bit 3—Priority Mode Bit (PR): 0 Fixed priority (channel 0 > […]» ; §9.3.3 p. 249-251.
- **IMPACT** : faible (les jeux utilisent rarement deux canaux DMAC simultanés en round-robin ; résultat global des deux transferts identique, seul l'ordre diffère).
- **CORRECTION** : maintenir un bit de priorité alterné mis à jour à chaque fin de transfert quand PR=1, et ordonner les canaux en conséquence ; effort S/M, test deux canaux armés simultanément avec PR=0/1 et vérifier l'ordre des accès.
- **RISQUE** : faible ; ordre observable dans les traces et par les périphériques.

#### SH2-06e — NMIF/AE non modélisés (NMI ne pose pas NMIF ; erreur DMA ne pose pas AE) ; arrêt des canaux sur NMI/AE absent
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `dmac_start` (`sh2.c:1116`) exige `(chip32(s,0xb0)&7u)==1u` (DME=1, NMIF=0, AE=0) mais aucun code ne pose NMIF lors d'un NMI (`sh2.c:1858-1870` traite le NMI sans toucher DMAOR) ni AE sur erreur DMAC (`bus_misaligned` arrête le CPU, SH2-01d) ; `dmac_write` (`sh2.c:1154-1163`) ne gère que CHCR/DMAOR bits DME/DE/TE.
- **PREUVE DOC** : `sh7604.txt`, §9.2.6 p. 243-244 : bit 2 AE (« Address error by DMAC »), bit 1 NMIF (« NMI has occurred. When the NMIF bit is set to 1, DMA transf […]»), §9.3.8 p. 283 : « When an NMI interrupt or DMAC address error occurs and the […]»
- **IMPACT** : faible à moyen (si un NMI arrive pendant un DMAC, un jeu attend l'arrêt des canaux ; les jeux n'utilisent guère NMI hors reset/bouton) ; erreur DMAC rare.
- **CORRECTION** : poser NMIF/AE dans DMAOR, arrêter les canaux actifs à la fin du cycle courant, et implémenter la règle d'acquittement (lire 1 puis écrire 0) ; effort M, dépendance SH2-01d et modèle bus ; test : NMI pendant DMAC actif → NMIF=1, canaux stoppés, reprise après clear.
- **RISQUE** : faible ; synchronisation des IRQ/NMI à ne pas modifier pour les jeux sans DMAC actif.

**Note SH2-06f — TCR=0 interprété comme 16M : conforme**
- `sh2.c:1123` : `if (!d->tcr) d->tcr = 0x1000000u;` correspond à `sh7604.txt` §9.2.3 p. 236 : « 16,777,216 (the maximum) when H'00000000 is set. » Pas de défaut.

---

### 3.7 FRT — entrée « FRT 16 bits » (audit : partiel)

#### SH2-07a — Horloge externe (CKS=3) non comptée
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/saturn_devices.h:24-27` :
  ```c
  24    static inline void frt_tick(uint8_t *oc, uint32_t *acc, unsigned cycles)
  25    {
  26        const unsigned cks = oc[0x16] & 3;
  27        if (cks == 3) return;
  ```
  Le compteur s'arrête purement et simplement en CKS=3.
- **PREUVE DOC** : `sh7604.txt`, §11.2.6 p. 302 : « Bits 1 and 0—Clock Select (CKS1, CKS0): […] 1 1 External clock: count at rising edge. » ; §11.4.1 p. 307 : « External Clock Operation: Set the CKS1 and CKS0 bits in TCR […]»
- **IMPACT** : faible en jeu (broche FTI/CLK externe non utilisée par les jeux Saturn standards ; usage dev/cartdev) ; toutefois un jeu qui configurerait CKS=3 arrêterait FRC.
- **CORRECTION** : compter les fronts sur une broche FTI modélisée (ou documenter que FTI est non câblé sur Saturn et forcer CKS=3 en mode externe simulé) ; effort M, dépendance : broches/interface cartdev ; test : front externe simulé et FRC+1.
- **RISQUE** : faible ; si FTI n'est pas câblé, le comportement d'arrêt est peut-être involontaire mais sans effet jeu.

#### SH2-07b — Sorties OLVLA/OLVLB (FTOA/FTOB) non modélisées
- **VERDICT : SANS OBJET** (broches FTOA/FTOB non observables sans circuit externe ; le cœur ne pilote aucune broche ; la fonctionnalité reste absente du modèle interne).
- **PREUVE CODE** : aucun code ne lit TOCR bits OLVL (`onchip[0x17]`) pour piloter une sortie ; `frt_tick` ne fait que poser OCFA/OCFB/OVF (`saturn_devices.h:24-53`) ; `saturn_devices_reset` stocke TOCR=0xE0 (`saturn_devices.c:445`).
- **PREUVE DOC** : `sh7604.txt`, §11.2.2 p. 298 : « When the OCR and FRC values are the same (compare match), t […]» ; §11.2.7 p. 303 (TOCR bits 1-0 OLVLA/OLVLB).
- **IMPACT** : nul en jeu (broches non connectées à un circuit observé dans l'émulation) ; pourrait concerner du matériel/cartdev.
- **CORRECTION** : ajouter des états de broche OLVLA/OLVLB et un hook d'observation ; effort S, test : compare A → niveau OLVLA ; ne pas chercher d'effet dans l'image.
- **RISQUE** : nul.

#### SH2-07c — IEDG ignoré / capture sur écriture MINIT-SINIT et non sur front FTI
- **VERDICT : SANS OBJET** (sur Saturn la capture est déclenchée par l'écriture MINIT/SINIT, pas par un front FTI externe ; l'audit présente cela comme un écart documentaire sans tenir compte de Sattechs).
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/saturn_devices.c:115-120` (`ici_apply`) et `141-150` (`saturn_ici`) ; `sh2.c:1281-1283` :
  ```c
  1281    if (physical - 0x01000000u < 0x01000000u && (width != 1 || (physical & 1)))   // MINIT / SINIT
  1282        saturn_ici(s, !((physical >> 23) & 1));   // $01000000 (MINIT) reaches the slave's FRT, $01800000 (SINIT) the master's
  ```
  `ici_apply` pose seulement `ICF` et l'IRQ (`onchip[0x11] |= 0x80; if(onchip[0x10]&0x80) ...`), sans lire IEDG ni copier FRC dans ICR.
- **PREUVE DOC** : `Sattechs.txt`, « Using Dual CPUs on the SEGA SATURN » §2.2 p. 1 : « the FRT input capture signal can be input to the slave CPU […]» ; §5 p. 5-6 détaille les écritures 16 bits 21000000H/21800000H. `sh7604.txt` §11.2.3 p. 299 et §11.2.6 p. 302 décrivent IEDG pour la broche FTI.
- **IMPACT** : faible à nul sur Saturn si FTI n'est pas câblé ; la capture par écriture est le mécanisme réel Saturn.
- **CORRECTION** : aucune pour IEDG (documenter que la capture Saturn est un événement d'écriture, pas un front FTI) ; en revanche corriger SH2-07d/07e/07f qui sont de vrais défauts du FRT.
- **RISQUE** : nul ; ne pas introduire de faux front externe.

#### SH2-07d — Capture d'entrée : la valeur FRC n'est jamais copiée dans ICR (`$FFFFFE18/19`)
- **VERDICT : CONFIRMÉ** (défaut supplémentaire non relevé par l'audit)
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/saturn_devices.c:115-120` :
  ```c
  115    static void ici_apply(uint8_t *onchip, uint32_t *pending)
  116    {
  117        onchip[0x11] |= 0x80;   // FTCSR.ICF
  118        if (onchip[0x10] & 0x80) *pending |= 1u << SATURN_IRQ_FRT_ICI;   // TIER.ICIE
  119    }
  ```
  Aucune écriture de `onchip[0x18]/[0x19]` (ICR, offset `$FE18-$FE19`), et `read_bus` ne lit que FRC (`sh2.c:946-955`). L'ICR reste à sa valeur de reset 0x0000.
- **PREUVE DOC** : `sh7604.txt`, §11.2.3 p. 299 : « When a rising edge or falling edge of the input capture sig […]» ; §11.4.5 p. 310 figure 11.10 : « Input capture input sets the input capture flag (ICF) to 1 […]»
- **IMPACT** : moyen à élevé pour les jeux/BIOS qui mesurent des délais entre deux captures MINIT/SINIT en lisant ICR (synchronisation maître-esclave, mesure de temps par FRT) ; l'ICF et l'IRQ fonctionnent, mais la valeur lue est 0.
- **CORRECTION** : dans `ici_apply`, copier FRC courant (`onchip[0x12]<<8|onchip[0x13]`) dans `onchip[0x18]=high, onchip[0x19]=low` au moment de la capture ; gérer ICR via TEMP ou lecture directe ; effort S ; test : `saturn_slave`/nouveau test, écrire MINIT à FRC connu, lire ICR = FRC capturé.
- **RISQUE** : faible ; ajouter l'écriture ICR ne change pas les IRQ ; mais les captures simultanées avec lecture FRC doivent être ordonnées selon §11.4.4.

#### SH2-07e — FTCSR : les drapeaux ICF/OCFA/OCFB/OVF peuvent être écrits à 1 par logiciel et effacés sans lecture préalable
- **VERDICT : CONFIRMÉ** (défaut supplémentaire non relevé par l'audit)
- **PREUVE CODE** : aucun traitement spécial de l'adresse `$FFFFFE11` dans `write_bus`/`read_bus` ; les écritures passent par `saturn_poke` (`sh2.c:1230-1265`), qui recopie l'octet tel quel dans `onchip[0x11]`. Ainsi écrire 0xFF met ICF/OCFA/OCFB/OVF à 1, et écrire 0 sans lecture préalable les efface.
- **PREUVE DOC** : `sh7604.txt`, §11.2.5 p. 300-301 : « Note: For bits 7, and 3 to 1, the only value that can be wr […]» ; « ICF […] Clear conditions: When ICF is read while set to 1, and then 0 is written to it » ; idem OCFA/OCFB/OVF p. 301.
- **IMPACT** : faible à moyen ; un jeu qui écrit FTCSR pour armer/désarmer CCLRA en laissant les autres bits à 1 peut se créer de fausses IRQ OVI/OCI ; un handler qui n'efface pas correctement peut boucler.
- **CORRECTION** : lors de l'écriture de FTCSR, ne permettre que la mise à 0 des bits 7,3,2,1 (et seulement si le flag a été lu à 1 depuis la dernière pose, à suivre par un latch ou au minimum masquer les écritures à 1) ; conserver CCLRA bit0 ; effort S/M ; test : écrire 0xFF ne pose pas les flags, write 0 après lecture efface, write 0 sans lecture ne l'efface pas (si l'on veut être strict).
- **RISQUE** : faible ; certains jeux écrivent 0 directement sans lecture préalable pour effacer (le masquage des écritures à 1 est sûr ; exiger la lecture préalable pourrait casser un jeu laxiste, à vérifier sur traces).

#### SH2-07f — OCR A/B : lecture après changement d'OCRS renvoie l'ancien OCR (pas le OCR sélectionné)
- **VERDICT : CONFIRMÉ** (défaut supplémentaire non relevé par l'audit)
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/sh2.c:1250-1256` :
  ```c
  1250    if (physical - 0xfffffe14u < 2u + (width == 2)) {   // OCRA / OCRB share $FE14: TOCR.OCRS picks the one the access reaches
  1251        uint8_t *oc = s->sh->onchip;
  1252        const unsigned at = (oc[0x17] & 0x10) ? 0x3a : 0x38;
  1253        oc[at] = oc[0x14] ^ 0xff; oc[at + 1] = oc[0x15] ^ 0xff;
  1254    }
  ```
  Les comparaisons lisent bien les copies inversées `0x38/0x3a`, mais la lecture de `$FE14/15` passe par `saturn_peek` générique qui lit `onchip[0x14/15]` (dernier octet écrit, pas le OCR sélectionné par OCRS). Après avoir écrit OCRA puis basculé OCRS=1 sans écrire OCRB, la lecture de `$FE14` renvoie la valeur de OCRA (ou un mélange) au lieu de OCRB=0xFFFF.
- **PREUVE DOC** : `sh7604.txt`, §11.2.7 p. 303 : « Bit 4—Output Compare Register Select (OCRS): OCRA and OCRB […]» ; §11.3 p. 304 : « When reading OCRA and OCRB, however, both upper and lower-b […]»
- **IMPACT** : faible à moyen (lecture de OCR rare ; certains jeux lisent OCR pour modifier un délai sans réécrire) ; la comparaison interne reste correcte.
- **CORRECTION** : dans `read_bus`, pour `$FE14/15`, renvoyer la valeur non inversée du OCR sélectionné (`at = OCRS?0x3a:0x38; ~onchip[at..]`), en lecture octet/word sans TEMP ; garder l'écriture actuelle ; effort S ; test : écrire A, basculer OCRS, lire B=FFFF, écrire B, lire A intact.
- **RISQUE** : faible ; vérifier les tests FRT existants (`sh2_divu` ne lit pas OCR).

#### SH2-07g — Accès 16 bits FRC/OCR non décomposé en deux octets TEMP au niveau bus
- **VERDICT : RÉFUTÉ** (l'audit décrit mal le code)
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/sh2.c:946-955` (lecture) et `1250-1257` (écriture) :
  ```c
  946    if (target == FRC_HIGH)
  947        s->sh->onchip[FRT_TEMP] = s->sh->onchip[0x13];
  948    else if (target == FRC_LOW)
  949        byte = s->sh->onchip[FRT_TEMP];
  ...
  1250    if (target == FRC_HIGH) {
  1251        s->sh->onchip[FRT_TEMP] = byte;
  1252    } else if (target == FRC_LOW) {
  1253        saturn_poke(s, FRC_HIGH, s->sh->onchip[FRT_TEMP]);
  1254        saturn_poke(s, FRC_LOW, byte);
  1255    }
  ```
  `FRT_TEMP` (`0x3c`) implémente exactement la sémantique TEMP de §11.3 : lecture octet haut → copie octet bas dans TEMP ; lecture octet bas → renvoie TEMP ; écriture octet haut → TEMP ; écriture octet bas → écrit 16 bits cohérents. Le code n'écrit donc pas directement les octets sans TEMP.
- **PREUVE DOC** : `sh7604.txt`, §11.3 p. 304 : « Writing to 16-bit Registers — The upper byte is written, wh […]» (et figure 11.3 p. 306).
- **IMPACT** : nul (FRC conforme pour TEMP ; seul OCR a le défaut SH2-07f).
- **CORRECTION** : aucune pour FRC ; corriger SH2-07f pour OCR.
- **RISQUE** : aucun.

---

### 3.8 WDT — entrée « WDT » (audit : partiel)

#### SH2-08a — Mode watchdog (reset interne/WDTOVF) non modélisé
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/saturn_devices.h:55-71` :
  ```c
  55    static inline void wdt_tick(uint8_t *oc, uint32_t *acc, uint32_t *irq_pending, unsigned cycles)
  ...
  68        if (v > 0xff) {
  69            *csr |= 0x80;
  70            if (!(*csr & 0x40)) *irq_pending |= 1u << SATURN_IRQ_WDT;
  71        }
  ```
  Si `WT/IT=1` (bit6), le code ne fait que poser OVF (à tort, cf. SH2-08e) et n'émet ni WDTOVF, ni reset interne, ni WOVF.
- **PREUVE DOC** : `sh7604.txt`, §12.3.1 p. 326 : « a WDTOVF signal is output […] If the RSTE bit in RSTCSR is […]» ; §12.2.3 p. 323 (RSTCSR WOVF/RSTE/RSTS).
- **IMPACT** : faible à moyen ; un jeu qui utilise le WDT pour se réinitialiser en cas de blocage ne redémarre pas ; la plupart des jeux utilisent le WDT en mode intervalle ou pas du tout.
- **CORRECTION** : implémenter le mode watchdog : à l'overflow, poser WOVF, si RSTE=1 déclencher reset power-on/manuel selon RSTS (réinitialiser l'état selon SH2-04g/h), sinon sortie WDTOVF observable ; effort M/L, dépendance RSTCSR (SH2-08b) et mécanisme de reset global ; test : mode watchdog, RSTE=1/RSTS=0 → reset, WOVF=1.
- **RISQUE** : moyen ; le reset interne global doit être coordonné avec le HLE/état, sinon boucle de reset ou perte d'état sauvegardé.

#### SH2-08b — RSTCSR (`$FFFFFE83`) non implémenté (WOVF/RSTE/RSTS, clés d'écriture, reset 0x1F)
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_devices.c:461-468` ne gère que les écritures WTCSR/WTCNT à `$FFFFFE80` :
  ```c
  461    void saturn_wdt_write(Saturn *s, uint32_t value)
  462    {
  463        uint8_t *csr = &s->sh->onchip[0x80], *cnt = &s->sh->onchip[0x81];
  ...
  466        if ((value >> 8) == 0xa5) { *csr = (uint8_t)((*csr & lo & 0x80) | (lo & 0x67)); ... }
  467        else if ((value >> 8) == 0x5a) *cnt = lo;
  468    }
  ```
  Aucune référence à `0x82/0x83` ; les écritures à `$FFFFFE82` sont stockées passivement par le chemin générique (`sh2.c:1258-1266`), sans clé `$A5/$5A`, et `onchip[0x83]` reste 0.
- **PREUVE DOC** : `sh7604.txt`, §12.2.3 p. 323-324 : RSTCSR initial H'1F, « Writing to RSTCSR: RSTCSR must be written by a word access […]» ; tableau 12.2 p. 320 (adresse écriture H'FFFFFE82, lecture H'FFFFFE83).
- **IMPACT** : faible ; RSTCSR ne sert qu'au diagnostic du reset WDT / mode watchdog, rare en jeu.
- **CORRECTION** : implémenter `saturn_wdt_write` pour `$FFFFFE82` (clés A5/5A, WOVF clear, RSTE/RSTS), initialiser RSTCSR=0x1F au reset, ne pas l'initialiser au reset interne WDT ; effort S, dépendance SH2-08a ; test : écriture clé invalide ignorée, A500 efface WOVF, 5Axx règle RSTE/RSTS.
- **RISQUE** : faible.

#### SH2-08c — OVF ne serait pas effacé par lecture puis écriture 0
- **VERDICT : RÉFUTÉ**
- **PREUVE CODE** : `saturn_devices.c:466` :
  ```c
  466        if ((value >> 8) == 0xa5) { *csr = (uint8_t)((*csr & lo & 0x80) | (lo & 0x67)); if (!(*csr & 0x80)) s->sh->irq_pending &= ~(1u << SATURN_IRQ_WDT); }
  ```
  Avec une écriture WTCSR clé `$A5` et `lo` bit7=0 (par exemple `$A500`), `(*csr & lo & 0x80)` vaut 0 : OVF est bien effacé (et l'IRQ WDT acquittée). Avec bit7=1, l'ancien OVF est conservé (écriture 1 impossible). Le comportement correspond à « write 0 clears ».
- **PREUVE DOC** : `sh7604.txt`, §12.2.2 p. 322 : « Bit 7—Overflow Flag (OVF) […] 0: No overflow of WTCNT in in […]».
- **IMPACT** : nul ; la seule nuance est que le code n'exige pas la lecture préalable (plus permissif), ce qui ne gêne pas les jeux.
- **CORRECTION** : aucune ; éventuellement ajouter le suivi lecture-1-puis-écriture-0 pour être strict, effort S, test `test_saturn_wdt.c` ; pas nécessaire.
- **RISQUE** : aucun ; rendre l'effacement plus strict pourrait casser un jeu qui écrit 0 sans lire.

#### SH2-08d — Valeurs de reset WDT fausses et bits réservés WTCSR (4-3) effacés au lieu de rester à 1
- **VERDICT : CONFIRMÉ** (défaut supplémentaire non relevé par l'audit)
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/saturn_devices.c:440-452` (`saturn_devices_reset`) n'initialise ni WTCSR (`oc[0x80]`), ni WTCNT (`oc[0x81]`), ni RSTCSR (`oc[0x83]`) ; l'état est mis à zéro par `memset` dans `saturn_reset` (`saturn_bus.c:144-150`), donc WTCSR=0x00 et RSTCSR=0x00 (au lieu de 0x18/0x1F ; WTCNT=0 est juste). De plus, `saturn_wdt_write` calcule `(*csr & lo & 0x80) | (lo & 0x67)` : le masque `0x67` efface les bits 4 et 3 réservés (qui doivent lire 1) à chaque écriture.
- **PREUVE DOC** : `sh7604.txt`, tableau 12.2 p. 320 : WTCSR initial H'18, RSTCSR initial H'1F ; §12.2.2 p. 323 : « Bits 4 and 3—Reserved. These bits always read 1. The write value should always be 1. » ; §12.2.3 p. 323 : « RSTCR is initialized to H'1F by input of a reset signal from the RES pin ».
- **IMPACT** : faible ; un jeu BIOS/outil qui lit WTCSR attend 0x18 (bits réservés à 1) ou teste RSTCSR après reset peut se tromper ; les IRQ WDT restent fonctionnelles.
- **CORRECTION** : initialiser `oc[0x80]=0x18`, `oc[0x83]=0x1F` dans `saturn_devices_reset`, et écrire WTCSR avec masque `| 0x18` (bits4-3 forcés à 1) ; effort S ; test : valeurs lues après reset et après écriture WTCSR.
- **RISQUE** : faible.

#### SH2-08e — OVF posé aussi en mode watchdog, contrairement à la doc
- **VERDICT : CONFIRMÉ** (défaut supplémentaire)
- **PREUVE CODE** : `saturn_devices.h:68-71` : `if (v > 0xff) { *csr |= 0x80; if (!(*csr & 0x40)) *irq_pending |= ...; }` ; la pose de `0x80` (OVF) n'est pas conditionnée à `WT/IT=0`.
- **PREUVE DOC** : `sh7604.txt`, §12.2.2 p. 322 : « Bit 7—Overflow Flag (OVF): Indicates that WTCNT has overflo […]» ; §12.2.3 p. 323 : WOVF (RSTCSR bit7) : « Set by WTCNT overflow in watchdog timer mode ; It is not set in interval timer mode. »
- **IMPACT** : faible (mode watchdog rare) ; un logiciel qui teste OVF en mode watchdog lit un faux débordement.
- **CORRECTION** : dans `wdt_tick`, si `(csr & 0x40)` (watchdog), poser WOVF/RSTCSR et non OVF ; sinon intervalle : poser OVF et IRQ ; effort S, dépendance SH2-08b ; test : overflow dans les deux modes vérifie OVF vs WOVF.
- **RISQUE** : faible.

---

### 3.9 BSC — entrées « BSC » et « Largeur d'accès et attentes du bus Saturn » (audit : absent / partiel)

#### SH2-09a — MCR/RTCSR/RTCNT/RTCOR absents ; refresh DRAM/SDRAM/pSRAM et modes mémoire absents
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/saturn_devices.c:442-448` n'initialise que BCR1/BCR2/WCR (`oc[0x1e2..0x1eb]`) ; aucune fonction ne traite les adresses `$FFFFFFEC-$FFFFFFF8` de manière particulière ; `write_bus`/`read_bus` les stockent passivement dans `onchip` (`sh2.c:1230-1266`, `saturn_bus.c:605-613`). Aucun compteur RTCNT ni génération de refresh/mode register SDRAM.
- **PREUVE DOC** : `sh7604.txt`, §7.2.4 p. 142-148 : MCR (`H'FFFFFFEC`) contrôle DRAM/SDRAM/PSRAM, RFSH/RMODE ; §7.2.5-7.2.7 p. 146-148 : RTCSR (`H'FFFFFFF0`, CKS2-0, CMF/CMIE), RTCNT (`H'FFFFFFF4`) compte et se compare à RTCOR (`H'FFFFFFF8`) ; §7.5-7.8 p. 165+ : refresh automatique et timings DRAM/SDRAM/pSRAM.
- **IMPACT** : nul à faible en jeu Saturn standard : la mémoire externe SDRAM de la console est derrière la SCU (ST-097) et non gérée par la BSC du SH7604 ; seuls du code de test/dev ou un usage mémoire direct sur CS2/CS3 du SH7604 (non câblé sur Saturn) seraient concernés.
- **CORRECTION** : si l'on veut la fidélité SH7604 complète, implémenter les registres et le refresh ; effort L, dépendance modèle de bus externe ; sinon documenter comme matériel non câblé et tester que les écritures sont stockées/relues comme registres. Test : RTCNT/RTCOR compare + CMIE.
- **RISQUE** : faible ; ne pas changer les coûts d'accès Saturn codés en dur qui sont calibrés sur les manuels VDP/SCU.

#### SH2-09b — WCR/BCR2 : largeurs de bus et wait states programmables non appliqués (coûts codés en dur)
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/sh2.c:455-500` : `bbus_read_cost` retourne 48/28/40 fixes, `bbus_write_wait` 32/19/11/5 fixes ; `sh2.c:620-637` : `wram_access_cost` retourne 7/14/8/16 fixes pour WRAM/ROM/backup ; aucune lecture de WCR (`onchip[0x1ea/0x1eb]`), BCR2 (`0x1e6/0x1e7`), BCR1 (`0x1e2/0x1e3`) pour calculer les cycles.
- **PREUVE DOC** : `sh7604.txt`, §7.2.2 p. 138-139 (BCR2 : largeur de bus CS1-CS3), §7.2.3 p. 140-141 (WCR : wait states CS0-CS3 et WAIT externe), §7.4 p. 163-164 (attentes programmables), §9.3.5 p. 258 : « The number of states in the bus cycle when the DMAC is the […]». Pour la Saturn : `ST-097` §3.6 p. 62-72, ASR0/ASR1/AREF règlent les attentes A-bus (CS0/CS1/CS2/dummy), non appliquées non plus (voir SCU-05a).
- **IMPACT** : faible à moyen ; les jeux Saturn standards n'écrivent pas WCR/BCR2 pour changer les temps (le BIOS les règle), mais les cartouches RAM/ROM et le bloc CD peuvent dépendre d'ASR/AREF (voir SCU-05a) ; en pratique impact surtout sur le timing fin et les cartouches lentes.
- **CORRECTION** : calculer les coûts d'accès à partir de WCR/BCR et ASR/AREF au lieu des constantes ; effort M/L, dépendance SH2-09a et SCU-05a ; test : modifier WCR puis vérifier cycles d'accès CS0/CS1, comparer aux tables §7.4.
- **RISQUE** : élevé pour la synchronisation : tous les coûts par défaut sont calés sur Saturnus et les manuels ; changer la formule par défaut décale les films TAS ; introduire un profil/option.

#### SH2-09c — Arbitrage SH7604 maître/esclave, bus release et WAIT externe non modélisés
- **VERDICT : CONFIRMÉ** (en distinguant la contention SH-2 déjà approximée par `bus_until`, voir MEM-06c)
- **PREUVE CODE** : `sh7604.txt` §7.9-7.10 ; code : aucun état BR/backoff/WAIT pin ; `sh2.c` n'a que `state.bus_until` et `bus_cache` pour sérialiser les accès, sans arbitrage BSC ni relâchement de bus (pas de bits de sortie BREQ/BRACK, pas de pins WAIT). `saturn_devices.c` n'a pas de modèle de broche WAIT.
- **PREUVE DOC** : `sh7604.txt`, §7.9 p. 185-199 (bus arbitration) et §7.10 p. 199-211 ; §7.3-7.4 p. 157-164 (WAIT et largeur de bus).
- **IMPACT** : faibl en jeu (pas de maître externe du bus SH7604 sur Saturn standard, le bus est partagé par la SCU mais pas via BREQ/BRACK SH7604) ; impact dev/cartdev.
- **CORRECTION** : implémenter si nécessaire le protocole BREQ/BACK et WAIT ; effort L ; sinon documenter comme non câblé. Test : cartdev simulé.
- **RISQUE** : faible.

---

### 3.10 SCI — entrée « SCI » (audit : absent)

#### SH2-10a — Machine d'émission/réception SCI absente (seuls les registres sont stockés)
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_devices_reset` (`saturn_devices.c:440-448`) écrit seulement SMR/BRR/SCR/TDR/SSR aux valeurs de reset ; aucune fonction SCI dans `sh2.c`/`saturn_devices.c` (grep `TDR`, `SSR`, `RDR`, `SCSPTR`, `SCI` vide hors commentaires et constantes) ; `write_bus`/`read_bus` stockent les octets on-chip passivement. Aucune IRQ ERI/RXI/TXI/TEI, aucun baud rate generator, aucun lien DMAC.
- **PREUVE DOC** : `sh7604.txt`, §13.1 p. 333 : « Serial Communication Interface (SCI) » ; §13.2 p. 334-345 (SMR, BRR, SCR, TDR, SSR, RDR, SCPTR) ; §13.3 p. 345-381 (fonctionnement asynchrone/synchrone/multiprocesseur, interruptions ERI/RXI/TXI/TEI, requêtes DMAC).
- **IMPACT** : nul en jeu commercial : le port série du SH7604 n'est pas utilisé par les jeux Saturn (réservé au debug/cartdev, cf. usage dev ; aucun périphérique série sur la carte). Impact réel uniquement pour code de diagnostic/cartdev.
- **CORRECTION** : implémenter la machine SCI (émetteur/récepteur, BRR/SCR/SSR, 4 IRQ, DMAC) si l'on veut la fidélité SH7604 complète ; effort L, dépendance SH2-04b/06a ; test boucle TX→RX asynchrone et synchrone.
- **RISQUE** : faible ; ne pas activer par défaut des IRQ SCI qui n'étaient jamais levées auparavant.

---

### 3.11 UBC — entrée « UBC » (audit : absent)

#### SH2-11a — User Break Controller absent
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : aucune occurrence de `BRCR`, `BARA`, `BARB`, `BAMRA`, `BAMRB`, `BBRA`, `BBRB`, `BDRB`, `BDMRB` dans `m0boy/targets/saturn/runtime/*` ; les adresses `$FFFFFE40-$FFFFFE5F` restent de simples octets `onchip` stockés par `saturn_poke`/`saturn_peek`. Aucun user break niveau 15/vecteur 12.
- **PREUVE DOC** : `sh7604.txt`, Section 6 p. 107-127 : « The user break controller (UBC) provides functions that sim […]» (§6.1 p. 108) ; §5.2.2 p. 82 : user break priorité 15, vecteur 12 (tableau 4.3 p. 67).
- **IMPACT** : nul en jeu commercial (outil de développement ; aucun jeu ne dépend du UBC).
- **CORRECTION** : implémenter les comparateurs A/B et le user break uniquement pour fidélité outil/dev ; effort L, dépendance modèle bus/exceptions ; test : break sur fetch/donnée, priorité 15, vecteur 12.
- **RISQUE** : nul ; laisser absent ne change pas les jeux.

---

### 3.12 Mode veille — entrée « SLEEP / modes de consommation » (audit : partiel)

#### SH2-12a — SBYCR jamais lu : SLEEP entre toujours en sleep, jamais en standby
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/sh2.c:2001-2035` : `case SATURN_HALT:` (opcode `0x001B` SLEEP) met `c->stop = SATURN_SLEEP` sans lire `onchip[0x91]` (SBYCR `$FFFFFE91`). Aucune référence à `0x91`/`SBY` dans le runtime.
- **PREUVE DOC** : `sh7604.txt`, §14.2.1 p. 387 : « Bit 7—Standby (SBY): Specifies transition to standby mode. […]» ; §14.3.1 p. 389 / §14.4.1 p. 389.
- **IMPACT** : faible en pratique (l'état standby/économie d'énergie n'a pas d'effet observable en jeu ; un jeu qui met SBY=1 puis SLEEP devrait éteindre horloges et attendre NMI/reset ; ici il reste en sleep et peut se réveiller sur IRQ au lieu d'attendre NMI).
- **CORRECTION** : lire SBYCR.SBY au SLEEP : si 0 comportement actuel ; si 1 entrer en standby (horloges/CPU/périphériques arrêtés, réveil uniquement NMI/reset, initialiser les modules selon tableau14.3) ; effort M/L, dépendance power-down ; test : SBY=1 + SLEEP + IRQ ne réveille pas, NMI réveille.
- **RISQUE** : faible ; les jeux utilisent SLEEP avec SBY=0 pour attendre le VBlank, ne pas changer ce chemin.

#### SH2-12b — Module standby (MSTP4-0 de SBYCR) non implémenté
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : aucune lecture de `onchip[0x91]` bits 4-0 dans `sh2.c`/`saturn_devices.c` ; DMAC/DIVU/FRT/SCI/MULT tournent toujours ; `onchip[0x91]` est stocké passivement.
- **PREUVE DOC** : `sh7604.txt`, §14.2.1 p. 387-388 : « Bit 4: MSTP4: Specifies halting the clock supply to the DMA […]» ; §14.5 p. 393.
- **IMPACT** : nul (économie d'énergie ; aucun jeu commercial ne dépend de l'arrêt des modules pour son comportement, sauf test de diagnostic).
- **CORRECTION** : si fidélité outil complète, masquer les ticks/IRQ et réinitialiser les registres des modules concernés selon MSTP ; effort M/L, dépendance SH2-04b/06/07/10 ; test : MSTP=1 coupe les IRQ FRT/DMAC.
- **RISQUE** : faible ; pourrait casser un jeu qui laisse MSTP par hasard à 1 en attendant que le module fonctionne (rare).

#### SH2-12c — Réveil du sleep sur erreur d'adresse DMA absent
- **VERDICT : CONFIRMÉ** (défaut supplémentaire non relevé)
- **PREUVE CODE** : `sh2.c:2008-2017` : la boucle sleep ne teste que `master_nmi_pending`, `smpc_done && clock_change`, et `saturn_irq_ready(s) < 0` ; une erreur d'adresse DMA arrête le CPU (`bus_misaligned`, `in_dmac` → `stop = SATURN_ADDRESS_ERROR`) sans réveiller ni passer par `saturn_irq_ready`.
- **PREUVE DOC** : `sh7604.txt`, §14.3.2 p. 389 : « Sleep mode is canceled by an interrupt, DMA address error, […]» et « Cancellation by a DMA Address Error: If a DMA address error […]» ; tableau 14.1 p. 386 liste « 2. DMA address error ».
- **IMPACT** : faible (erreur DMAC rare ; nécessite en plus un CPU en sleep pendant DMAC, possible car DMAC continue en sleep).
- **CORRECTION** : intégrer l'exception DMA address error (SH2-01d) et la tester comme condition de sortie de sleep ; effort S/M ; test : CPU SLEEP + DMAC non aligné → réveil et vecteur 10.
- **RISQUE** : faible.

---

## 4. Carte mémoire et temps de bus

Référence : **ST-097-R5-072694** (*SCU User's Manual*, rév. 5), §1.2 p. 4-5 (fig. 1.3/1.5), §3.6 p. 61-72 ; `Sattechs.txt` (« Using Dual CPUs on the SEGA SATURN »), `ST-TECH-46`, `ST-TECH-47`, `sh7604.txt` §7.

### 4.1 Carte globale — entrée « Carte globale » (audit : conforme + partiel zones non modélisées)

#### MEM-01a — Cartouche de données ROM sur A-bus CS0 (`$02000000` / `$22000000`) absente
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/saturn_bus.c:252-254` (`saturn_peek` : CS0/CS1 sans cartouche renvoient `$FF`), `saturn_bus.c:194-212` (seule la cartouche backup CS1 optionnelle est lue), `saturn_bus.c:423` (écriture backup CS1) ; aucune table de contenu ROM cart CS0.
  ```c
  252    // A-bus CS0/CS1 with no cartridge: the slot reads $FF, including the cartridge ID byte at $04FFFFFF ($FF = none);
  254    if (!offset) { ... return a - 0x02000000u < 0x03000000u || a - 0x05800000u < 0x00100000u ? 0xff : 0; }
  ```
- **PREUVE DOC** : `ST-TECH-46.txt` §1 p. 1 : « This data cartridge is a ROM cartridge for data that uses t […]» ; `ST-097-R5-072694.txt` §1.2 p. 4 : « A-Bus CS0 Region […] 32 Mbyte ».
- **IMPACT** : moyen à élevé pour les jeux sortis sur cartouche ROM de données (ex. extensions de données / titres cart-only) ; bloquant pour ces titres, nul pour les jeux CD standard.
- **CORRECTION** : charger une image ROM cart CS0 (option ligne de commande) et la mapper en lecture seule sur CS0 cache-through/aligné, avec ID/valeurs par défaut ; effort M/L, dépendance chargement d'image et état (cart_ram), test : lecture/écriture ROM, ID, miroir cache-through.
- **RISQUE** : faible pour les jeux CD ; le mapping peut décaler l'état sauvegardé (taille RAM cart/ROM) si ajouté dans `SaturnState` sans versionner le layout.

#### MEM-01b — Cartouche backup CS1 `$04000000` (512 Kio, octets impairs, ID `$21`) non standard, optionnelle
- **VERDICT : SANS OBJET** (outil de compatibilité TAS/Saturnus, pas un écart à un manuel Sega fourni)
- **PREUVE CODE** : `saturn_bus.c:194-212` :
  ```c
  194// The 4 Mbit backup memory cartridge Saturnus plugs in by default (compat with its TAS): A-bus CS1 $04000000-$04FFFFFF, 512 KiB seen on the odd
  195// bytes (the even ones read $FF), cartridge ID $21 in the last word.
  ...
  204        if (on) for (unsigned i = 0; i < 0x200; i += 0x10) memcpy(backup_ram + i, "BackUpRam Format", 16);
  ```
  Option `DEEPEEL_SAT_CART=backup`, éteinte par défaut.
- **PREUVE DOC** : `ST-097` §1.2 p. 4 décrit la région CS1 (16 Mio) sans imposer de périphérique ; `ST-162-R1-092994.txt` mentionne la bibliothèque BUP et la sauvegarde externe sans fixer ce mapping précis. Aucun manuel fourni ne spécifie la cartouche backup CS1 `$21` (identification observée/émulée).
- **IMPACT** : nul par défaut ; outil pour rejouer des films TAS Saturnus qui supposent cette cartouche.
- **CORRECTION** : aucune (ou documenter l'option dans README) ; effort S si l'on veut l'exposer clairement.
- **RISQUE** : nul ; laisser éteint par défaut préserve une console nue.

#### MEM-01c — Zone externe 1 `$00190000-$001FFFFF` non modélisée (lecture 0)
- **VERDICT : INCERTAIN**
- **PREUVE CODE** : `bus_region`/`bus_page` (`saturn_bus.c:35-68`) ne mappent pas `0x00190000` ; `saturn_peek` (`saturn_bus.c:252-254`) retourne 0 pour cette zone (car ni CS0/CS1 ni CS2) ; `saturn_poke` (`saturn_bus.c:417-424`) ignore les écritures.
- **PREUVE DOC** : `ST-097` §1.2 fig. 1.3 p. 4 mentionne « External Area 1 Region ~ » entre Backup-RAM (`0x00180000`) et Work-RAM-L (`0x00200000`), mais aucune section du manuel fourni ne décrit le périphérique ou le comportement de lecture/écriture de cette zone. `13-APR-94.txt` p. 8-9 ne la détaille pas non plus.
- **IMPACT** : nul en jeu commercial (zone d'extension externe non utilisée par les jeux CD standards) ; incertain pour matériel de dev.
- **CORRECTION** : si un périphérique est un jour identifié dans un manuel ST, l'implémenter ; sinon laisser tel quel et noter « non documenté ». Test : lecture/écriture ne doit pas perturber les régions voisines (déjà couvert par `saturn_bus`).
- **RISQUE** : nul.

#### MEM-01d — Modem / NetLink absent
- **VERDICT : INCERTAIN** (absence certaine dans le code, mais aucune preuve documentaire Sega dans `sega-docs-txt` ne décrit le NetLink)
- **PREUVE CODE** : le commentaire `saturn_bus.c:52-54` indique que hors bloc CD « nothing answers (the Yabause oracle reads $FF there and ign […]» ; aucun périphérique modem n'est modélisé ; la zone CS2 hors `$05890000-$0589003F` retourne `$FF` (`saturn_bus.c:252-254`).
- **PREUVE DOC** : aucun document du dossier `sega-docs-txt` (ni ST-097, ni ST-TECH, ni 13-APR-94) ne décrit le NetLink ou son UART ; on ne peut donc pas citer de phrase du manuel.
- **IMPACT** : nul pour les jeux hors ligne ; faible pour les jeux NetLink (peu nombreux) qui détectent son absence (comportement actuel cohérent avec une console sans modem).
- **CORRECTION** : ajouter un périphérique modem/CS2 si l'on vise le jeu en ligne (hors périmètre doc fourni) ; effort L, dépendance protocole non documenté.
- **RISQUE** : faible.

### 4.2 ROM/BIOS, SMPC, backup RAM, WRAM — entrées conformes

- ROM/BIOS 512 Kio, écritures ignorées, PC/SP lus en 0/4 (`saturn_bus.c:78-80,386-387`, `sh2.c:1256-1257`) : conforme à ST-097 p. 4 et sh7604 §4.2 p. 69. Pas de défaut.
- Backup RAM interne 64 Kio paire/impaire et format : conforme (mapping mot/octet `sh2.c:1246-1249`, `saturn_bus.c:183-185,209-212`, `saturn_nvram.c:12-20`) ; le format `BackUpRam Format` est celui documenté par ST-079B (texte « BackUpRam Format ») ; pas de défaut retenu.
- WRAM L `$00200000` 1 Mio et WRAM H `$06000000` 1 Mio (2 Mio) : conforme ST-097 p. 4 (`SATURN_WRAM_SIZE 0x100000`, `saturn.h:10-12`, `saturn_bus.c:40-41,61,65`). Pas de défaut.

#### MEM-02a — Interface SMPC : seule l'interface registres existe ; ports directs traités en mémoire passive
- **VERDICT : CONFIRMÉ** (même défaut que SMPC-07a ; voir ce point pour le détail)
- **PREUVE CODE** : `saturn_bus.c:43,61` (`R_SMPC`, 128 octets) ; `saturn_devices.c:1235-1252` (`saturn_mmio_write` sur COMREG/SF/IREG0) ; les autres octets `smpc[0x80]` sont écrits/lus passivement par `saturn_poke`/`saturn_peek`. Aucune broche, aucun protocole série pour DDR1/2, PDR1/2, IOSEL, EXLE.
- **PREUVE DOC** : `ST-169-R1-072694.txt` §1.4 p. 7-9 (registres PDR1/2, DDR1/2, IOSEL1/2, EXLE1/2, SH-2 direct mode) et §3.4 p. 86-103 (protocole série direct) ; `ST-TECH-42.txt` : « Use of the SH2's direct mode is prohibited — Always use the […]» (sauf Virtua Gun).
- **IMPACT** : nul pour les jeux conformes à ST-TECH-42 (INTBACK) ; moyen pour Virtua Gun, qui ne fonctionne qu'en mode direct (cité par ST-TECH-42).
- **CORRECTION** : voir SMPC-07a (implémenter le protocole direct série/peripheral) ; effort L.
- **RISQUE** : faible pour les jeux INTBACK ; indispensable pour Virtua Gun.

### 4.3 MINIT/SINIT — entrée « MINIT et SINIT » (audit : non vérifiable)

#### MEM-03a — Routage MINIT → FRT esclave, SINIT → FRT maître : l'audit se trompe, la doc Sattechs le spécifie
- **VERDICT : RÉFUTÉ** (le statut « non vérifiable » de l'audit est faux : la doc Sega fournie est explicite et le code est conforme)
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/saturn_devices.c:141-150` et `sh2.c:1281-1283` :
  ```c
  saturn_devices.c:141  // A write at $01000000.. (MINIT) triggers the FRT input capture of the slave, one at $01800000.. (SINIT) the master's.
  saturn_devices.c:143    if (!!s->state.in_slave == !!to_slave) { ici_apply(s->sh->onchip, &s->sh->irq_pending); return; }
  saturn_devices.c:145    if (!to_slave) { s->state.master_ici = 1; return; }   // the master is parked: delivered when the slave's step ends
  ...
  sh2.c:1281    if (physical - 0x01000000u < 0x01000000u && (width != 1 || (physical & 1)))   // MINIT / SINIT
  sh2.c:1282        saturn_ici(s, !((physical >> 23) & 1));
  ```
  Pour `$01000000` (bit23=0), `to_slave=1` → FRT de l'esclave ; pour `$01800000` (bit23=1), `to_slave=0` → FRT du maître. Les miroirs `$21000000`/`$21800000` sont masqués à 27 bits par `saturn_bus_address`, donc mappés sur les mêmes adresses.
- **PREUVE DOC** : `Sattechs.txt` (« Using Dual CPUs on the SEGA SATURN », Technical Bulletin #28), §2.2 p. 1 : « the FRT input capture signal can be input to the slave CPU […]» ; §5.1 p. 6 : « To trigger the FRT input capture interrupt from the master […]» ; §5.2 p. 6 : « To trigger the FRT input capture interrupt from the slave C […]». ST-097 §1.2 p. 4 nomme seulement les régions MINIT/SINIT.
- **IMPACT** : nul (le code est correct ; l'audit avait mis « non vérifiable » par omission du bulletin technique présent dans le dossier).
- **CORRECTION** : aucune dans le code ; corriger l'audit (statut → conforme sur le routage ; reste SH2-07d pour la valeur ICR non capturée). Test : `saturn_slave` vérifie déjà MINIT/SINIT ; ajouter lecture ICR.
- **RISQUE** : aucun ; ne pas inverser le routage, cela casserait la synchronisation maître/esclave de nombreux jeux.

### 4.4 A-bus CS0/CS1/CS2 et RAM cart — entrée « A-bus … » (audit : partiel)

#### MEM-04a — RAM cart : seul le mode 32 Mbit (4 Mio, ID `$5C`) existe ; mode 8 Mbit (ID `$5A`) absent
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn.h:13-14` :
  ```c
  13  #define SATURN_CART_RAM_BASE 0x02400000u
  14  #define SATURN_CART_RAM_SIZE 0x400000u
  ```
  `saturn_bus.c:251` : `if (s->cart_ram_enabled && saturn_physical(addr) == 0x04ffffffu) return 0x5c;` ; aucune taille 1 Mio / ID 5Ah ni registre de banque.
- **PREUVE DOC** : `ST-TECH-47.txt` §3 p. 1 : « Since 22400000h - 227FFFFFh on SEGASATURN's memory map is a […]» ; §5 p. 2 : « Cartridge Capacity 8Mbit → 5Ah ; 32Mbit → 5Ch » ; §5 : « You should consider the future expendability of ID […] by v […]»
- **IMPACT** : faible à moyen ; les jeux qui testent `5Ah` uniquement (ou 1 Mio) ne détectent pas la carte 4 Mio (le code ne renvoie que 5Ch) ; la plupart des jeux supportant la RAM cart testent 5Ah/5Ch ou 5Ch.
- **CORRECTION** : supporter les tailles 1/4 Mio et IDs 5Ah/5Ch configurables, avec miroir DRAM0/DRAM1 (§3 table 1) ; effort M, dépendance option cartouche et état ; test : lecture ID selon taille, bornes DRAM0/DRAM1.
- **RISQUE** : faible ; changer la taille par défaut peut changer le comportement des jeux qui supposent 4 Mio.

#### MEM-04b — Écriture d'initialisation `$257EFFFE` (mot) ignorée
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `$257EFFFE` est masqué à 27 bits → `$057EFFFE`, dans la zone A-bus dummy/CS1 non mappée ; `saturn_poke` (`saturn_bus.c:417-424`) et `bus_offset` retournent 0/ignorent l'écriture ; aucun état d'initialisation de cartouche n'est enregistré.
- **PREUVE DOC** : `ST-TECH-47.txt` §4 p. 2 : « Write “1” to the address: 257EFFFEh (W/O) in word size. Not […]» ; §9 p. 3 : « Write "1" in word size on the initialization address 257EFFFEh (W/O). »
- **IMPACT** : faible (l'écriture est W/O et sans lecture de retour ; les jeux qui l'émettent ne voient pas d'échec matériel, mais un jeu qui vérifierait l'effet ou utilise l'init pour vider/activer ne l'obtient pas).
- **CORRECTION** : intercepter l'écriture mot à `$257EFFFE` (miroir 27 bits) et initialiser/activer la RAM cart (éventuellement vider la DRAM selon spec) ; effort S/M, dépendance MEM-04a ; test : écrire 1 mot, vérifier état/initialisation.
- **RISQUE** : faible ; si l'écriture vidait la RAM cart, attention aux jeux qui attendent la persistance dans la même session ?

#### MEM-04c — SCU DMA refusé sur la RAM cart (source et destination) alors que la lecture DMA SCU est autorisée par ST-TECH-47
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/saturn_devices.c:298-321` (`dma_destination`, `dma_b_bus_source`) n'incluent pas `SATURN_CART_RAM_BASE`/`SATURN_CART_RAM_SIZE` ; `dma_burst` (`saturn_devices.c:358-360`) rejette alors le transfert (`return -1` → `dma_unsupported` + IRQ 12). `saturn_native`/tests ne couvrent que les accès CPU.
- **PREUVE DOC** : `ST-TECH-47.txt` §7 p. 2 : « As for DMA, you can use either SH2 DMA or SCU DMA. […] Writ […]» (lecture SCU DMA autorisée, écriture SCU DMA interdite).
- **IMPACT** : moyen pour les jeux/cartes RAM qui chargent des données par SCU DMA depuis la RAM cart (lecture autorisée) ; l'écriture SCU DMA doit en revanche être refusée.
- **CORRECTION** : autoriser la source `SATURN_CART_RAM_BASE..+SIZE` dans `dma_b_bus_source` (ou un test A-bus), garder la destination interdite ; effort S, dépendance MEM-04a ; test : SCU DMA RAM cart → WRAM réussit, SCU DMA WRAM → RAM cart doit échouer/DMA illegal ; SH2 DMAC dans les deux sens conforme doc.
- **RISQUE** : faible.

#### MEM-04d — Dummy A-bus `$05000000` : données non définies et ASR1 (bus size/wait/previous read) non appliqué
- **VERDICT : CONFIRMÉ** (absence de temporisation/config ASR1 ; la valeur de donnée lue dans le dummy n'est pas spécifiée par la doc et reste hors défaut)
- **PREUVE CODE** : `saturn_peek` (`saturn_bus.c:252-254`) retourne 0 pour le dummy (ni CS0/CS1 ni CS2), `saturn_poke` l'ignore ; ASR1 stocké dans `scu[0xb4..0xb7]` (`saturn.h:208`, écriture générique) n'est jamais lu pour calculer largeur/attentes/précharge/previous read (voir SCU-05a).
- **PREUVE DOC** : `ST-097` §1.2 p. 4 : « A-Bus Dummy Region 8 Mbyte » ; §3.6 p. 62 (ASR1 CS2/dummy) et p. 69-72 : « The access length (boundary) is indicated while burst acces […]». La valeur de donnée lue dans dummy n'est pas spécifiée.
- **IMPACT** : faible (zone de test/debounce matériel, rarement lue par les jeux).
- **CORRECTION** : appliquer au moins ASR1 pour les coûts d'accès et tailles ; définir une valeur de lecture cohérente avec le mapping matériel si connue ; effort M, dépendance modèle A-bus ; test : écriture ASR1 puis mesure des cycles et éventuelle largeur 8-bit.
- **RISQUE** : faible.

### 4.5 Temps de bus — entrée « Temps de bus » (audit : partiel)

#### MEM-06a — ASR0/ASR1/AREF (wait states programmables A-bus CS0/CS1/CS2, refresh) non appliqués
- **VERDICT : CONFIRMÉ** (même défaut que SCU-05a)
- **PREUVE CODE** : `saturn_bus.c:43-67` mappe la SCU en octets passifs ; aucun calcul de cycles d'accès CS0/CS1/CS2 ne consulte `scu[0xb0..0xbb]` ; les coûts B-bus/WRAM/ROM/CD sont codés en dur dans `sh2.c:460-500,625-637,925-928` ; `saturn_devices.c:323-330` (`dma_word_cost`) ne consulte pas ASR.
- **PREUVE DOC** : `ST-097` §3.6 p. 61-72 : ASR0 (`25FE00B0`) « CS0/CS1 space, normal/burst cycle wait number set bit, bus […]» ; ASR1 (`25FE00B4`) pour CS2 et dummy ; AREF (`25FE00B8`) refresh enable/wait ; §3.2 p. 41-45 A-bus access timing.
- **IMPACT** : faible à moyen ; les cartouches RAM/ROM configurent ASR/AREF (ST-TECH-47 §8) et peuvent attendre une vitesse/timing donnée ; en jeu, impact surtout sur le temps (pas sur les données) sauf un périphérique qui exige une largeur 8-bit (non modélisée).
- **CORRECTION** : lire ASR0/ASR1/AREF et en dériver les coûts d'accès A-bus (largeur 8/16, wait normal/burst, précharge, refresh) ; effort M, dépendance modèle temporel bus et MEM-06b/c ; test : valeurs ST-TECH-47 ASR0=0x23301FF0, AREF=0x13, comparer cycles d'accès.
- **RISQUE** : moyen pour la synchronisation ; les coûts actuels sont calibrés sur Saturnus, changer le défaut décale les traces ; prévoir profil/option.

#### MEM-06b — Contention fine SH-2 / DMA / VDP sur le bus non modélisée
- **VERDICT : CONFIRMÉ** (nuancer MEM-06c : la contention entre les deux SH-2 est, elle, approximée par `bus_until`)
- **PREUVE CODE** : `sh2.c:550-563` (`bus_occupy` sur `state.bus_until`) sérialise les accès SH-2 avec un coût forfaitaire ; mais `vdp1_event`/`vdp2` ne réservent pas le bus pendant leurs accès VRAM, et `dma_burst` (`saturn_devices.c:346-382`) utilise un `dma_halt`/`bus_halt` forfaitaire (`dma_word_cost`) sans conflit avec les accès VDP1/VDP2 en cours. Les pics de latence B-bus documentés (« more than 10 wait cycles » ST-013 p.19 ; attente CPU pendant l'affichage ST-058 §3.3 p.35) ne sont pas calculés.
- **PREUVE DOC** : `ST-013-R3-061694.txt` p. 19 : « Because access is performed after assigning an order of pri […]» ; `ST-058-R2-060194.txt` §3.3 p. 35 : « Read access by VDP2 is always given priority over read/writ […]» ; `ST-097` §1.1/1.3 (bus B 16 bits, arbitrage).
- **IMPACT** : faible à moyen (timing fin ; pas de résultat de données faux, sauf collision de cycle rare).
- **CORRECTION** : ajouter un budget d'accès VDP1/VDP2 par cycle et faire attendre les accès CPU/DMA en conflit ; effort L, dépendance modèle vidéo/bus ; test : contention WRAM/VDP2 avec captures de cycles ; comparer aux traces matérielles/Saturnus.
- **RISQUE** : élevé pour la synchronisation (tous les films).

#### MEM-06c — « Contention entre les deux SH-2 non modélisée » : affirmation trop forte, la contention est partiellement modélisée
- **VERDICT : RÉFUTÉ** (partiellement : un bus partagé existe pour les accès SH-2 ; ce qui manque est la contention fine avec VDP/DMA, cf. MEM-06b)
- **PREUVE CODE** : `sh2.c:473-485` et `550-563` :
  ```c
  473// Shared SH-2 bus and SH7604 cache (Saturnus ss.cpp BusRW, sh7095.inc): a work RAM read costs 7 bus clocks, a
  474// write 4 (rounded up to a four-clock boundary), one 16-byte line fill costs 7.  A cache hit costs nothing.  The
  475// bus clock is global, so a slave access delays the master and vice versa.
  ...
  557    const uint64_t now = cpu_now(s) + 1u;
  558    uint64_t start = now > s->state.bus_until ? now : s->state.bus_until;
  559    s->state.bus_until = start + cost;
  ```
  `state.bus_until` est partagé entre les deux SH-2 (le même `SaturnState`), et `bus_occupy` aligne chaque accès sur la fin de l'accès précédent ; `saturn_bus_test`/`saturn_cache` couvrent l'ordre/alias. La contention est donc modélisée au grain accès, même si elle n'est pas un modèle de pipeline complet.
- **PREUVE DOC** : `Sattechs.txt` §2.1 p. 1 : « If the slave CPU and master CPU conflict during external ac […]» ; `sh7604.txt` §7.9-7.10 (arbitrage) — le modèle `bus_until` répond au besoin fonctionnel minimum.
- **IMPACT** : nul pour ce point précis (l'affirmation d'absence est fausse) ; l'impact réel est couvert par MEM-06b (contention fine).
- **CORRECTION** : corriger l'audit ; conserver `bus_until` ; éventuellement proposer un profil plus fin.
- **RISQUE** : aucun.

#### MEM-06d — Coûts CS2/lecture CD figés à 16 cycles pour toute largeur de lecture, 8 cycles par écriture 16 bits
- **VERDICT : INCERTAIN**
- **PREUVE CODE** : `sh2.c:925-928` : `bus_occupy(s, 16u, 1)` pour toute lecture CS2 (commentaire « reference fetches a read as two 16-bit accesses, hence 16 b […]») ; `sh2.c:1211-1218` : écriture `width == 4 ? 16u : 8u`.
- **PREUVE DOC** : `ST-058` p. 3 / `ST-097` §3.6 p. 62 (largeur de bus CS2 réglée par A2SZ 16 bits/8 bits) ; aucun manuel fourni ne donne 16 cycles fixes pour une lecture de 32 bits sur CS2 ; ST-097 §3.2/§2.1 donne des timings liés à ASR1. Le commentaire invoque « the reference » (Yabause/Saturnus), pas la doc Sega.
- **IMPACT** : faible (timing du bloc CD/registres seulement).
- **CORRECTION** : dériver CS2 de ASR1 (A2SZ, wait normal, precharge) quand MEM-06a sera fait ; garder l'actuel comme profil de compatibilité ; test comparé à ASR1.
- **RISQUE** : faible à moyen ; les traces CD/films sont sensibles au timing des accès registres CD.

### 4.6 Miroirs et zones ouvertes — entrée « Miroirs et zones inaccessibles » (audit : conforme + partiel)

#### MEM-07a — Codes de retour des zones ouvertes (CS0/CS1/CS2 non mappées `$FF`, autres 0) : non spécifiés par la doc
- **VERDICT : SANS OBJET** (la doc ne définit pas ces valeurs ; le code suit Yabause/Saturnus et l'ID cartouche)
- **PREUVE CODE** : `saturn_bus.c:252-254` et `saturn_peek`/`saturn_poke` (`saturn_bus.c:236-258,410-424`) :
  ```c
  254    if (!offset) { ... return a - 0x02000000u < 0x03000000u || a - 0x05800000u < 0x00100000u ? 0xff : 0; }
  ```
- **PREUVE DOC** : `ST-097` §1.2 fig. 1.3 p. 4 marque seulement « Indicates areas that can't be accessed » (hachures) pour certaines zones, sans imposer une valeur de lecture ; `ST-097` ne spécifie pas `$FF` vs `0`. Le comportement open-bus `$FF` est une convention d'émulateur ; le commentaire `saturn_bus.c:52-54` documente l'usage NetLink (absence de modem = `$FF`).
- **IMPACT** : nul tant que les jeux détectent correctement l'absence de cartouche (ID `$FF` testé) ; l'absence de cartouche ROM CS0 est MEM-01a.
- **CORRECTION** : aucune ; ajouter test documentant les valeurs par zone si souhaité.
- **RISQUE** : faible ; changer `$FF` en 0 ferait croire à un modem NetLink présent (`saturn_bus.c:252-253`).

### 4.7 Cartographie de deepeel — entrée « Cartographie de deepeel » (audit : partiel)

#### MEM-08a — Carte du profileur / abstraction deepeel : outil interne, pas un écart à la doc Sega
- **VERDICT : SANS OBJET**
- **PREUVE CODE** : `memscan/src/mach/saturn_machine.c:36` (`#define RAM_SIZE (2 * SATURN_WRAM_SIZE)`), `saturn_machine.c:1389-1390` (domaines `wram`/`lram`), `saturn_machine.c:146-154` (mapping des adresses WRAM) ; le profileur `memscan/src/profiles/saturn.c` répertorie les registres par régions ; test de parité `memscan/tests/saturn_memmap_parity.py` (ligne 6 : « usage: saturn_memmap_parity.py DEEPEEL MAP_DIR »).
- **PREUVE DOC** : `ST-097` §1.2 p. 4 est la référence de la carte ; il n'impose pas l'architecture interne de deepeel ni la façon dont un profileur nomme les domaines. Les accès aux périphériques non modélisés restent observés sans effet : c'est une limite d'outil, cohérente avec les absences déjà listées (cartouche ROM, etc.).
- **IMPACT** : nul pour l'émulation ; impact exploratoire seulement (couverture des zones non modélisées).
- **CORRECTION** : aucune ; maintenir `saturn_memmap_parity` et la documentation outil.
- **RISQUE** : aucun.

---

## 5. SCU

Références : **ST-097-R5-072694** (*SCU User's Manual*), §2.1 p. 16-26 (DMA), §2.2 p. 27-33 (interruptions/timers), §2.3 p. 34-40 (DSP), §3.2-3.6 p. 41-73, §4 p. 75-140 ; **ST-240-A/B** (assembleur/simulateur DSP).

### 5.1 DMA direct et indirect — entrées §5.1 (audit : conforme/partiel, partiel/divergent, partiel, partiel)

**Note SCU-01a — Masques de compteur (20 bits niveau 0, 12 bits niveaux 1-2) et adresses 27 bits : conformes**
- **PREUVE CODE** : `saturn_devices.c:384-394` : `size_mask = channel ? 0x0fffu : 0xfffffu`, `count = peek32(base+8) & size_mask`, `if (!count) count = size_mask + 1` ; `src/dst = saturn_physical(peek32(...))`.
- **PREUVE DOC** : `ST-097` §3.2 p. 42 fig. 3.3/3.4 : « Level 0 transfer byte number (1~20 [bit 19~0]) […] up to 1 MByte » ; « Level 2-1 transfer byte number (1~12 [bit 11~0]) […] maximum of 4 Kbytes » ; fig. 3.1/3.2 adresses 26-0.
- **IMPACT** : nul ; pas de défaut. (Le défaut de « répétition » de l'audit est couvert par SCU-01b.)

#### SCU-01b — Direct/indirect : DxR/DxW ne sont jamais réécrits (RUP/WUP sans effet entre deux activations)
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/saturn_devices.c:384-424` :
  ```c
  384    static void dma(Saturn *s, unsigned channel)
  385    {
  386        const uint32_t base = SATURN_SCU + channel * 0x20;
  387        uint32_t src = saturn_physical(peek32(s, base));
  388        uint32_t dst = saturn_physical(peek32(s, base + 4));
  ...
  391        const uint32_t mode = peek32(s, base + 0x14);
  ...
  404        // Indirect: ...
  ```
  Aucun appel à `poke32` sur `base` (DxR) ou `base+4` (DxW) ; `mode` bits 16 (RUP) et 8 (WUP) ne sont jamais lus (seul bit24 indirect). Après un transfert, les registres restent aux valeurs de départ.
- **PREUVE DOC** : `ST-097` §3.2 p. 46 fig. 3.10 : « Read Address Update Bit (2 [bit 16]…) DxRUP: This bit decid […]» ; « Write Address Update Bit (3 [bit 8]…) DxWUP » ; §2.1 p. 22 : « When the read address update bit is 1, the second read star […]» ; §2.1 p. 24-25 mode indirect save/update.
- **IMPACT** : moyen ; les jeux qui arment un DMA automatique (VBlank/HBlank) avec RUP=1/WUP=1 pour avancer dans une zone (transferts de tuiles, palettes, listes, flux audio) voient toujours le même bloc initial copié au lieu du suivant ; les transferts uniques restent corrects.
- **CORRECTION** : à la fin de `dma()` (direct et indirect), si RUP=1 écrire `DxR += count` (ou fin de plage selon doc), si WUP=1 écrire `DxW += count` (ou adresse après table en indirect), en gardant les valeurs si 0 ; effort M, dépendance table indirecte (SCU-01c) et masques de compteur ; test : activer deux DMA VBlank successifs avec RUP/WUP 0/1 et vérifier registres et données ; risque : synchronisation des jeux qui utilisent RUP/WUP (comportement corrigé attendu, mais peut changer des traces existantes qui dépendaient du bug).

#### SCU-01c — Mode indirect : ordre des champs du descripteur inversé par rapport au manuel (l'audit reprend l'erreur du code)
- **VERDICT : CONFIRMÉ** (erreur grave de l'audit : le manuel décrit `{source, destination, octets|fin<<31}`, le code et l'audit décrivent `{octets, destination, source|fin<<31}`)
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/saturn_devices.c:400-416` :
  ```c
  402        // Indirect: the write-address register points at a table of {byte count, destination, source|end<<31}.
  403        uint32_t table = dst;
  404        for (unsigned entry = 0; entry < 256; entry++, table += 12) {
  ...
  408            const uint32_t n = peek32(s, table) & 0xfffffu, d = saturn_physical(peek32(s, table + 4));
  409            const uint32_t r = peek32(s, table + 8);
  ...
  411            if (dma_burst(s, saturn_physical(r & 0x7fffffffu), d, n ? n : 0x100000u, add) < 0) goto unsupported;
  412            if (r & 0x80000000u) break;
  ```
  Le code lit `n` (octets) dans le 1er mot long, `d` (destination) dans le 2e, `r` (source + bit de fin) dans le 3e. Le test `memscan/tests/test_saturn_scu_dma.c:26-29` construit ses tables dans ce même ordre (`{8, dest, source}`), donc ne détecte pas l'écart.
- **PREUVE DOC** : `ST-097` §2.1 p. 23-24, figure 2.6 p. 20 et figure 2.8 p. 23 : chaque entrée de 12 octets est « First Read Address / First Write Address / First Transfer Byte Number » ; l'exemple figure 2.8 écrit à `6000000H`: `4000000H` (source), `5C00000H` (destination), `20H` (octets) ; l'entrée finale `6000018H`: `5A00000H` (source), `6081000H` (destination), `80000015H` (octets=0x15 avec bit31 = end code). Phrase p. 23-24 : « DMA transfer continues as long as "1" of this bit remains undetected » (bit de fin dans le mot « transfer byte number »).
- **IMPACT** : élevé pour tout jeu utilisant le DMA indirect conforme au manuel : le code prend l'adresse source comme nombre d'octets (masqué 20 bits), la destination correcte, et le nombre d'octets comme adresse source (masqué 31 bits) ; soit `dma_unsupported`/IRQ 12, soit transfert vers une adresse absurde. Tout jeu dont le chargement de niveau utilise le DMA indirect (courant sur Saturn pour les tables de commandes/VRAM) casse.
- **CORRECTION** : dans `dma()` mode indirect, lire `src = peek32(table)`, `dst = peek32(table+4)`, `count = peek32(table+8) & 0xfffff` (ou 0x100000 si 0) et `end = peek32(table+8) & 0x80000000` ; appeler `dma_burst(src, dst, count, add)` ; mettre à jour DxW si WUP=1 ; corriger le test `test_saturn_scu_dma.c` pour construire les tables selon la doc ; effort S/M, dépendance SCU-01b ; test : table de 3 entrées de la figure 2.8 et vérification des octets/destinations/arrêt.
- **RISQUE** : élevé sur les traces si des jeux/tests utilisaient déjà la disposition erronée (impossible pour un jeu conforme) ; vérifier tous les tests `saturn_scu_dma`, `saturn_hle` et films TAS après correction.

#### SCU-01d — Indirect : table > 256 entrées sans code de fin tronquée silencieusement
- **VERDICT : CONFIRMÉ** (défaut mineur)
- **PREUVE CODE** : `saturn_devices.c:404` : `for (unsigned entry = 0; entry < 256; entry++, table += 12)` ; à 256 il sort de la boucle puis `raise_irq(s, 11 - channel); return;` sans dépassement ni IRQ illegal.
- **PREUVE DOC** : `ST-097` §2.1 p. 19-24 : « DMA transfer is repeated until the end code is detected » ; le manuel ne fixe pas de limite à 256 entrées (le buffer est en WRAM-high 1 Mio, une table de 256 entrées = 3072 octets est arbitraire). Le bit de fin doit être détecté.
- **IMPACT** : faible (une table de plus de 256 entrées est rare, mais un jeu générant beaucoup de petits blocs pourrait l'atteindre).
- **CORRECTION** : boucler jusqu'à détection du bit de fin (avec borne de sécurité fondée sur la taille WRAM et/ou compteur d'IRQ) ; effort S ; test : table de 300 entrées sans fin → 300e traitée, avec fin à 260.
- **RISQUE** : faible ; boucle infinie si table corrompue sans fin : garder borne mémoire (1 Mio /12) et signaler.

#### SCU-01e — Sources/destinations autorisées trop restrictives : A-bus CS0/CS1/CS2 (hors port CD) refusé, VDP1 FB source limité à 256 Kio
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_devices.c:298-321` :
  ```c
  298    static int dma_destination(uint32_t addr, unsigned width)
  299    {
  300        return in_wram(addr, width) ||
  301               range_contains(addr, width, 0x05a00000, 0x80000) ||
  304               range_contains(addr, width, SATURN_VDP1, 0x80000) ||
  305               range_contains(addr, width, SATURN_VDP1_FB, 0x80000) ||
  ...
  312    static int dma_b_bus_source(uint32_t addr, unsigned width)
  313    {
  314        return range_contains(addr, width, 0x05a00000, 0x80000) ||
  317               range_contains(addr, width, SATURN_VDP1_FB, 0x40000) ||
  ```
  Aucune plage `0x02000000-0x05FFFFFF` (A-bus CS0/CS1/CS2) dans `dma_destination` ni `dma_b_bus_source` (hors port CD traité spécialement `port`), ni `SATURN_CART_RAM_BASE` ; `dma_burst` renvoie -1 → `dma_unsupported`/IRQ 12.
- **PREUVE DOC** : `ST-097` §1.1 p. 2 : « The DMA controller controls the internal level 2-0 as well […]» ; §2.1 p. 21 exemple direct : « a 1 Kbyte transfer […] from address 2000000H (A-Bus area) t […]» ; figure 2.2 p. 17 « DMA Transferable Area when activated from the Main CPU » : A-Bus Connection, B-Bus Connection, Work RAM-H Area.
- **IMPACT** : moyen ; jeux cartouche ROM/RAM cart utilisant le DMA SCU (lecture A-bus) ou transferts vers des registres/cartes ; les jeux CD standards (source WRAM/B-bus + destination VDP/WRAM) ne sont pas concernés.
- **CORRECTION** : ajouter les plages A-bus valides (CS0/CS1/CS2, RAM cart en lecture seulement pour CS0), le miroir complet VDP1 FB 0x80000 en source, et respecter les restrictions ST-TECH-47 (pas d'écriture DMA SCU vers RAM cart) ; effort M, dépendance MEM-04c ; test : DMA depuis `0x02000000` vers WRAM (ex. manuel), DMA lecture RAM cart, destination cart RAM refusée.
- **RISQUE** : faible ; vérifier que la zone A-bus autorisée ne laisse pas passer des adresses invalides (IRQ DMA illegal attendue).

#### SCU-02a — Facteurs de démarrage Timer 0 (3), Timer 1 (4) et Sound Req (5) absents
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_devices.c:426-433` (`trigger`) est appelé dans `saturn_devices.c` uniquement aux événements 6 (sprite, l.737), 2 (HBlank, l.789), 0 (VBlank-In, l.821), 1 (VBlank-Out, l.843) ; aucun `trigger(s, 3)`, `trigger(s, 4)` ni `trigger(s, 5)` (grep) ; le déclenchement GO (facteur 7) est traité dans `saturn_mmio_write` (`saturn_devices.c:1283-1286`).
- **PREUVE DOC** : `ST-097` §3.2 p. 46 table 3.4 : « 011 Timer 0 signal receive and enable bit setting ; 100 Tim […]».
- **IMPACT** : moyen ; un jeu qui déclenche un transfert DMA SCU sur Timer 0/1 (souvent utilisé pour le streaming audio/tiles/VDP2) ou Sound Req (SCSP) ne voit jamais le transfert ; chargements synchronisés absents.
- **CORRECTION** : appeler `trigger(s, 3)` à la compare Timer 0 (`saturn_devices.c:798-799`), `trigger(s,4)` à l'événement Timer 1 (`l.800`), et `trigger(s,5)` lorsque `saturn_snd_tick` lève l'IRQ Sound Req (`l.751`) ; effort S, dépendance timers/SCSP ; test : chaque facteur arme un DMA et vérifie le transfert.
- **RISQUE** : faible ; ajouter des déclenchements peut activer des transferts auparavant ignorés dans les tests/films.

#### SCU-02b — DSTP `$05FE0060` (DMA force-stop) sans effet
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : aucun traitement de `addr == SATURN_SCU + 0x60` dans `saturn_mmio_write` (`saturn_devices.c:1230-1290`) ; l'écriture est stockée passivement dans `scu[0x60..0x63]` ; `dma()`/`trigger()` ne consultent pas ce bit.
- **PREUVE DOC** : `ST-097` §3.2 p. 47 fig. 3.11 : « DMA Force-Stop Register (Register: DSTP) Initial Value 0000 […]»
- **IMPACT** : faible (registre de debug, rare en jeu) ; un programme qui force l'arrêt d'un DMA en cours continue le transfert.
- **CORRECTION** : dans `saturn_mmio_write`, si `addr == SCU+0x60 && width==4 && (value&1)` mettre le flag DSTP et arrêter les DMA en cours (et interdire leur redémarrage comme la doc le note « cannot be used again ») ; effort S, dépendance DMA ; test : lancer un DMA long, écrire 1, vérifier arrêt/IRQ.
- **RISQUE** : faible.

#### SCU-02c — DSTA `$05FE007C` (DMA status) reste à 0, jamais calculé
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : aucune écriture de `scu[0x7c..0x7f]` dans `saturn_devices.c` ; `saturn_mmio_write` ne traite que IMS `0x0a0`/IST `0x0a4`/DxEN (`0x10+`) ; `peek32` sur `SCU+0x7c` renvoie 0 (état initial).
- **PREUVE DOC** : `ST-097` §3.2 p. 47-50 fig. 3.13 : « DMA Status Register (Register: DSTA) […] DACSD bit22, DACSB […]» ; « Shows whether the bus is being accessed during DMA ».
- **IMPACT** : faible (statut de debug/observation ; certains jeux peuvent poller D0MV/DDMV pour attendre la fin d'un transfert au lieu de l'IRQ, ce qui donne un faux « terminé » immédiat).
- **CORRECTION** : calculer DSTA à la lecture (ou le maintenir) à partir des canaux actifs, des accès A/B/DSP et des états standby/interrupt ; effort M, dépendance DMA/DSP ; test : pendant un DMA, lire D0MV=1/DACSB etc, puis 0 après fin.
- **RISQUE** : faible à moyen pour jeux qui pollent D0MV (corriger est bénéfique mais change timing).

#### SCU-02d — Priorité des niveaux 2>1>0, préemption et standby (DxWT/DxBK) non modélisés ; canaux exécutés séquentiellement 0,1,2
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `trigger` (`saturn_devices.c:426-433`) boucle `for (channel = 0; channel < 3; channel++)` et appelle `dma(s, channel)` immédiatement et synchroniquement ; aucun état actif/standby ni préemption ; `dma()` ne vérifie pas de canal en cours.
- **PREUVE DOC** : `ST-097` §3.2 p. 48-49 fig. 3.12/3.13 : « There are three DMA levels, beginning at the highest priori […]» (p. 41) ; « When high level DMA is operating […] low level DMA […] will […]» (p. 47) ; DxBK/DxWT/DxMV décrits p. 49.
- **IMPACT** : faible à moyen ; deux DMA simultanés de niveaux différents peuvent s'entrelacer/mal se terminer (un seul exécuté à la fois sur le bus) ; la plupart des jeux utilisent un seul canal ou des canaux sur des événements disjoints.
- **CORRECTION** : gérer des transferts en cours par canal avec préemption par niveau (2 > 1 > 0), standby/interrupt flags et reprise ; effort M/L, dépendance modèle temporel DMA ; test : deux canaux actifs simultanément, vérifier ordre et DxBK/DxWT.
- **RISQUE** : moyen pour la synchronisation des DMA existants.

#### SCU-03a — Interruptions : « Sound Req jamais levé » — RÉFUTÉ
- **VERDICT : RÉFUTÉ**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/saturn_devices.c:748-752` :
  ```c
  748    if (s->state.snd.on) {
  749        if (saturn_snd_tick(s, cycles)) raise_irq(s, 6);
  ```
  et `saturn_m68k.c:380-435` (`saturn_snd_tick`) : il retourne `(reg16(s, 0x42c) & reg16(s, 0x42a) & 0x7ff) != 0`, c'est-à-dire SCIPD/MCIEB bits 0-10 (dont timers/sample/other CPU) → source SCU 6 (Sound Request, vecteur 0x46, niveau 9). Le test `saturn_sound_cpu_test`/`saturn_sound` couvre les IRQ son. La table `levels[] = {..., 9, ...}` en `saturn_devices.c:223` mappe bien source 6 → 9 et `saturn_irq_vector` `0x40+6=0x46`.
- **PREUVE DOC** : `ST-097` §2.2 p. 33 : « Sound-Request Interrupt: This interrupt occurs from the SCS […]» ; tableau 2.1 p. 27 : bit6 Sound Request, vecteur 46, niveau 9.
- **IMPACT** : nul ; l'audit sous-estime la couverture des interruptions SCU.
- **CORRECTION** : corriger l'audit ; aucune correction code. Test éventuel : IRQ SCSP timer/sample → prise source 6 vecteur 0x46.
- **RISQUE** : aucun.

#### SCU-03b — Interruptions : « System Manager jamais levé » — RÉFUTÉ
- **VERDICT : RÉFUTÉ**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/saturn_devices.c:668-671` (fin de `smpc_service`) :
  ```c
  668        else if (s->state.intback_ports & 8u) {
  669            if (intback_time_optimised(s)) intback_sample(s);
  670            smpc_peripherals(s);
  671        }
  672        raise_irq(s, 7);
  ```
  (le `raise_irq(s, 7)` est dans la branche `if (command == SMPC_INTBACK)` après la publication du rapport, l. 670-672). Source 7 = System Manager, vecteur 0x47, niveau 8 (`saturn_devices.c:223`, `0x40+7`). Le test `saturn_pad` vérifie l'IRQ SMPC (via source 7).
- **PREUVE DOC** : `ST-097` §2.2 p. 33 : « SMPC Interrupt: Detailed information about interrupt that o […]» ; tableau 2.1 p. 27 : bit7 System Manager, source SM, vecteur 47, niveau 8 ; `ST-169` §2.4 p. 35 : « SMPC Interrupt: The word “generation” means that a SMPC int […]»
- **IMPACT** : nul ; l'affirmation de l'audit est fausse.
- **CORRECTION** : corriger l'audit ; aucune correction code.
- **RISQUE** : aucun.

#### SCU-03c — Interruptions : PAD interrupt (source 8) jamais levé
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `raise_irq(s, 8)` n'existe nulle part dans le runtime (grep `raise_irq` : sources 0,1,2,3,4,5,6,7,9,10,11,12,13,16) ; `smpc_command`/`intback` ne lèvent pas la source 8 ; les ports manettes sont échantillonnés uniquement par INTBACK (`smpc_peripherals`/`intback_sample`).
- **PREUVE DOC** : `ST-097` §2.2 p. 33 : « PAD Interrupt: The occurrence of this interrupt depends on […]» ; tableau 2.1 p. 27 : bit8 PAD Interrupt, source PAD, vecteur 48, niveau 8 ; `ST-169` §1.4/§3 (EXLE/PAD interrupt) p. 7-9/74.
- **IMPACT** : faible à moyen ; jeux qui utilisent l'interruption PAD (rare, plutôt via INTBACK polling) ne sont pas réveillés sur front manette.
- **CORRECTION** : générer la source 8 sur changement d'état des ports (ou selon EXLE/broches PAD) si l'on modélise les manettes en direct ; effort M, dépendance modèle manettes/SMPC ; test : front bouton → IST bit8 et IRQ48 niveau8.
- **RISQUE** : faible ; ne pas ajouter d'IRQ PAD parasites sur les jeux qui n'en attendent pas.

#### SCU-03d — Latch SCU (`SAT_SCU_LATCH`) vs simple bit de statut : écart volontaire Saturnus
- **VERDICT : SANS OBJET** (pas un écart à la doc : la doc ST-097 §3.5 p. 59-60 décrit le statut IST mais pas le mécanisme exact de latch/arbitrage de la SCU ; le code suit une mesure Saturnus commentée)
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/saturn_devices.c:157-180` :
  ```c
  157#ifndef SAT_SCU_LATCH
  158#define SAT_SCU_LATCH 1   // Saturnus behaviour; 0 gives the plain status bit of Ymir
  159#endif
  ...
  163// latch (ILevel/IVec) the master takes when its SR mask allows; while the latch is held no other SCU source is
  164// presented, and the source can assert again into IPending behind it.
  ```
  `scu_latch_update`/`saturn_irq_ack` l.166-214.
- **PREUVE DOC** : `ST-097` §2.2 p. 27-29 (tableau 2.1 facteurs, vecteurs, niveaux) et §3.5 p. 57-60 (IMS/IST) ne décrivent pas le latch interne de présentation au CPU ; le comportement exact d'un jeu qui garde masqué pendant deux VBlank n'est pas tabulé dans le manuel.
- **IMPACT** : nul à faible ; choix de synchronisation documenté (§13.1), déjà validé par `saturn_hblank`/`saturn_dma_end`.
- **CORRECTION** : aucune ; conserver `SAT_SCU_LATCH=1` par défaut et documenter l'option 0 (Ymir) dans les tests ; test comparatif deux VBlank masqués.
- **RISQUE** : élevé si changé (toutes les IRQ SCU des films TAS) ; ce n'est pas un défaut documentaire mais un profil de compatibilité.

#### SCU-04a — Timer 0 : compteur simulé par `k % frame_lines == T0C`, référence de reset décalée de VBlank OUT, et incréments hors zone active
- **VERDICT : CONFIRMÉ** (défaut supplémentaire ; l'audit le déclare « équivalent pour un T0C fixe », ce qui est faux dès que le compteur doit partir de VBlank OUT)
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/saturn_devices.c:788-800` :
  ```c
  788    // SCU timer 0 matches T0C, and timer 1 can be gated by the same match.
  789    // The timer 1 in-line position (T1S) is not modelled.
  790    if (first_line <= last_line) {
  791        const uint8_t *scu = s->state.scu;
  792        const uint32_t t0c = ((uint32_t)scu[0x92] << 8 | scu[0x93]) & 0x3ff;
  ...
  797        for (uint32_t k = first_line; k <= last_line; k++) {
  798            const int t0 = k % saturn_frame_lines(s) == t0c;
  799            if (t0) raise_irq(s, 3);
  800            if ((t1md & 1u) && (!(t1md & 0x100u) || t0)) raise_irq(s, 4);
  ```
  Le compteur matériel est remis à zéro par VBlank OUT (ligne `out_lines` = 8 en NTSC, `saturn_devices.c:832-843`), et incrémenté par HBlank-IN ; le code compare `k mod frame_lines` avec `k` compté depuis le frame wrap (ligne 0). L'écart est de `out_lines` (8 lignes NTSC, 32/24/16 PAL) et le code compte aussi les lignes de VBlank (k parcourt 1..263) alors que HBlank n'est émis par le code que jusqu'à `active_lines` (`saturn_devices.c:780`).
- **PREUVE DOC** : `ST-097` §2.2 p. 29-30, figure 2.12 : « Timer 0: Values are cleared by V-Blank-OUT interrupt recept […]» ; §3.4 p. 55 : « (Timer 0 is a counter that increases on receiving a H-Blank […]» ; §3.2 p. 46 : T0C bits 9-0.
- **IMPACT** : moyen ; tous les jeux qui utilisent Timer 0 pour un effet raster (split, palette par ligne, HBlank/timer DMA) voient l'IRQ décalée de 8 lignes NTSC (ou 32/24/16 PAL) et/ou comptée pendant le VBlank ; un jeu qui règle T0C sans tenir compte du décalage se décale.
- **CORRECTION** : maintenir un compteur Timer 0 réel : remise à zéro à l'événement VBlank OUT (`out = out_lines*line_cycles`), incrément à chaque HBlank (ou à chaque ligne selon le câblage exact, à vérifier avec les figures §2.2), comparer au moment où le compteur atteint T0C (et gérer T0C=0) ; effort M, dépendance modèle temporel vidéo ; test : mesurer le nombre de lignes entre VBlank OUT et l'IRQ source 3 pour T0C=5/10, comparer NTSC/PAL.
- **RISQUE** : élevé pour la synchronisation (toutes les IRQ Timer 0/DMA raster et films TAS) ; à faire avec un profil de compatibilité Saturnus si les films sont calés sur l'ancien décalage.

#### SCU-04b — Timer 1 : pas de décompte à 7 MHz, T1S ignoré, IRQ émise à chaque HBlank sans position intra-ligne
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_devices.c:789-800` (même bloc) : `t1md` lu, puis `if ((t1md & 1u) && (!(t1md & 0x100u) || t0)) raise_irq(s, 4);` ; aucune lecture de T1S `$05FE0094` (bits 8-0), aucun compteur décrémenté à 7 MHz, aucune distinction de phase dans la ligne ; `saturn_devices.c:739-751` ne fait que les événements de ligne.
- **PREUVE DOC** : `ST-097` §2.2 p. 31-32 : « Timer 1: Data of the Timer 1 data set register […] is set b […]» ; §3.4 p. 55-56 : T1S bits 8-0, T1MD bit8 « 0 Interrupt occurs at each line ; 1 Occurs only at lines indicated by Timer 0 », TENB bit0.
- **IMPACT** : moyen ; les jeux qui calent un effet de ligne ou un délai sur T1S (valeur >0) obtiennent une IRQ à la fin de la ligne (HBlank) au lieu d'un point précis dans la ligne ; ceux qui utilisent T1S comme délai intra-ligne voient un décalage ; le mode « ligne » et le masque TENB sont, eux, corrects.
- **CORRECTION** : maintenir un compteur Timer 1 9 bits rechargé depuis T1S à chaque HBlank et décrémenté au rythme 7 MHz (φ/4) dans `saturn_devices_tick`/événement intra-ligne, déclencher source 4 au passage à 0, gérer T1MD bit8/TENB ; effort M/L, dépendance modèle temporel ; test : T1S=N → délai N*(4 clocks?) et position exacte ; mode T1MD=1 uniquement sur ligne Timer0.
- **RISQUE** : élevé pour synchronisation ; profil de compatibilité nécessaire pour les films.

**Note SCU-04c — Timer 0 : valeur T0C=0 et remise à zéro hors VBlank OUT (déjà couvert par SCU-04a)**
- Pas de défaut distinct au-delà de SCU-04a ; le cas T0C=0 est à traiter dans la même correction (comparaison au démarrage après clear).

#### SCU-05a — A-bus : ASR0/ASR1/AREF stockés mais jamais appliqués aux accès CS0/CS1/CS2 (wait states, largeur 8/16, précharge, refresh, burst)
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/saturn_bus.c:43-67` mappe la SCU comme un tableau passif ; `saturn_devices.c:1230-1290` ne traite que CD/VDP1/SMPC/DSP/IMS/IST/DMA ; `saturn_devices.c:712-850` (tick) ne fait aucun cycle de refresh ; `sh2.c:460-500` ne lit ni ASR0 (`0xb0`), ni ASR1 (`0xb4`), ni AREF (`0xb8`), ni RSEL/VER. Le commentaire `sh2.c:470-472` dit que les coûts viennent de Saturnus/BBusRW_DB.
- **PREUVE DOC** : `ST-097` §1.2 p. 4 (carte), §3.6 p. 62-72 : ASR0 `25FE00B0` (CS0/CS1) et ASR1 `25FE00B4` (CS2/dummy) : « bus size set bit (0=16 bit, 1=8 bit) », « normal cycle wait number set bit », « burst cycle wait number », « external wait effective bit », « precharge insert bit » ; AREF `25FE00B8` : « A-Bus Refresh Output Effective Bit » et « refresh wait number » ; §1.1 p. 2 : « interfaces multiple processors connected through their respective I/F and buses ».
- **IMPACT** : moyen ; les cartes RAM/ROM (ST-TECH-47 §8 fixe ASR0=0x23301FF0, AREF=0x13) et les jeux compatibles attendent des timings/tailles de bus cohérents ; en pratique données correctes mais timing faux, et un périphérique 8-bit (rare) mal lu ; impact sur synchronisation.
- **CORRECTION** : stocker la configuration et l'appliquer dans `wram_access_cost`/`dma_word_cost`/modèle A-bus (largeur 16 vs 8 => nombre de beats, wait normal/burst par CS, précharge, refresh périodique AREF) ; effort M/L, dépendance SCU-02/04 et modèle bus ; test : avec ASR0/AREF de ST-TECH-47, mesurer les cycles d'un accès CS0/CS1 et vérifier largeur 16 bits ; avec A2SZ=1, vérifier deux accès octet.
- **RISQUE** : élevé pour les films TAS (coûts par défaut) ; introduire un profil « doc » ou n'appliquer que si les registres diffèrent des valeurs par défaut/BiOS.

#### SCU-05b — RSEL/VER : VER non renseigné (et écriture acceptée), RSEL non exploité
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_bus.c:60-68`/`saturn_devices.c:440-452` laissent `scu[0xc4..0xcb]` à zéro et génériquement lisibles/écrits ; aucun code ne lit `RSEL` (`0xc4`, bit0) pour la configuration SDRAM ni `VER` (`0xc8`, bits3-0) ; `saturn_mmio_write` ne protège pas VER en lecture seule.
- **PREUVE DOC** : `ST-097` §3.7 p. 73 : « SCU SDRAM Select Bit (Register: RSEL) Initial Value 0000000 […]» ; §3.7 p. 73 fig. 3.32 : « VER3-0 (R) Version number bit 3~0: Shows the SCU chip versi […]» (initial value 00000000H).
- **IMPACT** : faible ; un logiciel qui lit la version de la SCU attend 0 ou une version particulière ; en écriture, un registre R accepte actuellement les écritures (divergence mineure) ; RSEL n'a pas d'effet car la Work RAM est fixe 1 Mio par région sur Saturn (à vérifier : la console a 2 Mio SDRAM en 4 Mbitx2 ?).
- **CORRECTION** : rendre VER lecture seule (ignorer les écritures), retourner 0 ou la version réelle ; pour RSEL, appliquer si la taille SDRAM dépend de ce bit ou au moins conserver R/W ; effort S ; test : écriture VER ignorée, lecture constante ; RSEL relu.
- **RISQUE** : faible ; certains jeux peuvent écrire VER par erreur et lire ensuite, ne pas casser si un jeu attend une valeur non nulle.

#### SCU-05c — AIACK / A-bus externe : pas de cycle d'acquittement, pas de classification 16 bits, vecteur fixe 0x50, interruptions externes 1-15 absentes
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_devices.c:150-152,201-202` : seule la source `SATURN_IRQ_EXT0` existe (IST bit16, niveau7, vecteur 0x50) ; `saturn_bus.c`/`saturn_devices.c` ne traitent pas `AIACK $05FE00A8` (stockage passif) ; `saturn_irq_vector` l.227-238 n'a pas de lecture de classification 16 bits ; pas de sources 1-15 (IST bits17-31).
- **PREUVE DOC** : `ST-097` §3.6 p. 61 fig. 3.23 et table 3.9 : « If interrupt is requested, the A-Bus interrupt acknowledge […]» ; §2.2 p. 27-28 tableau 2.1 : bits17-31 External Interrupt 00-15, vecteurs 50-5F, niveaux 7/4/1 (bit16 ext00 vecteur50 niveau7, bits17-19 vecteurs51-53 niveau7, bits20-22 niveau4, bits23-31 niveau1).
- **IMPACT** : faible à moyen ; cartouches/modems avec IRQ A-bus (rares) non gérés ; jeux sans périphérique A-bus interrupteur non concernés.
- **CORRECTION** : implémenter AIACK (cycle ack A-bus, lecture classification 16 bits, choisir vecteur 0x50-0x5F selon classification, masques IST bits16-31, niveaux) ; effort M/L, dépendance bus A et périphériques ; test avec cartouche/module simulant une IRQ A-bus.
- **RISQUE** : faible ; ne pas modifier le comportement EXT0 pour les jeux existants.

### 5.2 DSP du SCU — entrées « Horloge, programme et données » (conforme), « ALU » (partiel), « MVI/JMP... » (partiel), « DMA du DSP » (partiel), « Interruption DSP » (conforme avec réserve)

#### SCU-06a — ALU : cas limites de débordement/saturation « non couverts par un test dédié » (audit : partiel)
- **VERDICT : INCERTAIN**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/saturn_scudsp.c:71-247` (`dsp_general`) : ADD/SUB calculent C/V 32 bits, AD2 C/V 48 bits (`l.99-126`), flags S/Z via `zs32`/`zs48`, V cumulé par `|=` et remis à 0 uniquement à la lecture du statut (`saturn_scudsp.c:573-581`). `test_saturn_scu_dsp.c` ne teste que MVI/ADD/D1/branchement/DMA ; aucun test des limites ADD/SUB/AD2.
- **PREUVE DOC** : `ST-097` §4.5 p. 97-116 : ADD : « S ; 1 when result is negative, Z ; 1 when result is 0, C ; […]» ; SUB/AD2 etc ; §3.3 p. 51 : V « reset by the read out ». La doc ne tranche pas clairement le caractère collant de V avant lecture ni les bornes exactes de ADD 32 bits dans AC 48 bits.
- **IMPACT** : faible à moyen (programmes DSP de jeux : filtres, matrices, effets ; cas limites rares).
- **CORRECTION** : écrire des tests exhaustifs ADD/SUB/AD2 sur bornes signées 32/48 bits et comparer au modèle Saturnus/ST-240-B ; clarifier si V doit être écrasé ou cumulé ; effort M, dépendance ST-240-B ; test : valeurs 0x7FFFFFFF+1, 0x80000000-1, 48 bits min/max, lecture statut.
- **RISQUE** : faible ; modifier les flags peut changer le comportement de programmes DSP existants (jeux) ; valider contre Saturnus.

#### SCU-06b — « Destinations D1 0x8/0x9 ignorées » et « source D1 limitée » : pas un écart
- **VERDICT : RÉFUTÉ**
- **PREUVE CODE** : `saturn_scudsp.c:200-244` (`dsp_general`, D1) :
  ```c
  225        switch (dst) {
  226        case 0x0: case 0x1: case 0x2: case 0x3: ... data RAM
  232        case 0x4: d->rx = src; break;
  233        case 0x5: d->p = (int32_t)src; break;
  234        case 0x6: d->rao = src; break;
  235        case 0x7: d->wao = src; break;
  236        case 0x8: case 0x9: break;
  237        case 0xA: d->lop = src & 0xFFFu; break;
  238        case 0xB: d->top = (uint8_t)(src & 0xFFu); break;
  239        case 0xC: ... CT0 ... case 0xF: ... CT3 ...
  ```
  et source `l.204-223` : `0x0-0x7` data RAM (avec CT++), `0x8`/`0xB-0xF` = 0xFFFFFFFF, `0x9`=ALU low, `0xA`=ALU high.
- **PREUVE DOC** : `ST-097` §4.5 p. 118-119, tableaux `[d] Selections` (MOV SImm,[d]) et `[s] Selections` (MOV [s],[d]) : 0000-0011 DATA RAM0-3,CTx++, 0100 RX, 0101 PL, 0110 RA0, 0111 WA0, 1000 unused, 1001 unused, 1010 LOP, 1011 TOP, 1100-1111 CT0-3 ; pour `[s]` : 0000-0011 DATA RAM0-3, 0100-0111 DATA RAM0-3 avec CTx++, 1000 « no field », 1001 ALU LOW, 1010 ALU HIGH ; les codes indiqués « unused » ne sont pas définis. Le code traite exactement les codes définis.
- **IMPACT** : nul (les valeurs « ignorées » sont réservées).

- **CORRECTION** : aucune ; corriger l'audit. Test éventuel : vérifier qu'une destination unused n'écrit rien.
- **RISQUE** : aucun.

#### SCU-06c — « Conditions V/END non testées comme conditions » et « MVI dest 0x8/0xB non écrits » : pas des écarts
- **VERDICT : RÉFUTÉ**
- **PREUVE CODE** : `saturn_scudsp.c:35-44` (`test_cond`) teste Z bit0, S bit1, C bit2, T0 bit3, polarité bit5, activation bit6 ; `saturn_scudsp.c:251-276` (`dsp_mvi`) traite destinations 0x0-0x7 data/RX/P/RAO/WAO, 0xA LOP, 0xC PC/TOP+delayed jump ; ignore explicitement le reste.
- **PREUVE DOC** : `ST-097` §4.2 p. 80-83 tableaux 4.1-4.4 : conditions listées = Z, S, C, T0, combinaisons ZS/NZS (ainsi que polarités) ; aucune condition V ou END n'existe dans les listes MVI/JMP. §4.5 p. 121 (MVI) : `Destination = MC0~MC3, RX, PL, RA0, WA0, LOP, PC` ; tableau `[d]` : 1000 unused, 1001 unused, 1011 unused, 1101/1110/1111 unused ; seuls 0000-0111, 1010, 1100 sont définis. Le code implémente tous les codes définis.
- **IMPACT** : nul.
- **CORRECTION** : aucune ; corriger l'audit. Test : opcode MVI dest 0xB n'écrit aucun état ; conditions Z/S/C/T0/ZS/NZS vérifiées.
- **RISQUE** : aucun.

#### SCU-07a — DMA du DSP : temps de bus et priorité bus « approximatifs » (constantes Saturnus)
- **VERDICT : SANS OBJET** (choix de modèle temporel mesuré; la doc ST-097 ne fournit pas de table de cycles par transfert DSP)
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/saturn_scudsp.c:1-6` (modèle déclaré porté de Saturnus), `l.279-295` (`dsp_word_cost`, `dsp_bus`), `l.370-414` (décompte de `t0_until` par coût) ; `l.490-510` (`saturn_scudsp_tick` granularité 64).
- **PREUVE DOC** : `ST-097` §1.1 p. 2 : « DSP operates at half the frequency of the main CPU. As a re […]» ; §4.3 p. 87-89 : le transfert DMA se fait par unités long mot, sans table de cycles de bus détaillée ; §4.4/4.5 ne donnent que les règles de hold, adresses, compteur. Aucune valeur de cycles exacte dans ST-097 pour les accès A/B/WRAM du DSP.
- **IMPACT** : faible à moyen (timing des transferts DSP vers WRAM/SCSP/CD ; un jeu qui synchronise sur le compteur T0 ou le nombre d'instructions peut dériver si le coût diffère).
- **CORRECTION** : aucune pour la fidélité documentaire ; documenter les constantes Saturnus et proposer un profil doc/mesure ; test comparatif Saturnus sur les trois classes (13/8/16 cycles).
- **RISQUE** : élevé si modifié (films et synchronisation des jeux utilisant le DSP SCU) ; c'est un écart volontaire déjà listé au §13.1.

#### SCU-07b — DMA DSP : chargement de la RAM programme sans vérifier l'arrêt du DSP
- **VERDICT : INCERTAIN**
- **PREUVE CODE** : `saturn_scudsp.c:407-412` :
  ```c
  407            if (drw & 0x4) {
  408                if (!(drw & 0x3)) d->prog[d->pc++] = db;   // write program RAM
  409            } else {
  ```
  aucun test `dsp_running(d)` autour de l'écriture programme (contrairement aux ports CPU 0x84/0x8C, `l.542-553` qui testent `!dsp_running(d)`).
- **PREUVE DOC** : `ST-097` §2.3 p. 34 : « Load DSP Program […] 2) Write the transfer start address to […]» ; §4.4 p. 89 « Loading a Program by the DMA command » ne précise pas explicitement si le DSP doit être arrêté, mais l'exemple n'active pas EX avant chargement. L'exigence d'arrêt est explicite pour les ports CPU (§3.3 p. 52-54) mais pas réitérée pour le DMA.
- **IMPACT** : faible (les jeux chargent le programme avant de lancer EX) ; un programme chargé pendant l'exécution pourrait corrompre le programme courant.
- **CORRECTION** : si le DMA vers PRG arrive pendant `dsp_running`, ignorer ou lever une condition (selon mesure) ; effort S, test : DMA PRG pendant EX=1 ne modifie pas prog.
- **RISQUE** : faible ; vérifier qu'aucun jeu ne charge le programme par DMA en cours d'exécution (peu probable).

#### SCU-07c — DMA DSP : adresses hors des trois classes (A-bus/B-bus/WRAM) ignorées silencieusement ; classe B incomplète (registres VDP2 `$05F80000` exclus)
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_scudsp.c:288-295` :
  ```c
  289    static int dsp_bus(uint32_t addr)
  290    {
  291        if (addr - 0x02000000u <= 0x038FFFFFu) return 0;
  292        if (addr - 0x05A00000u <= 0x0051FFFFu) return 1;
  293        if (addr >= 0x06000000u) return 2;
  294        return -1;
  295    }
  ```
  et `saturn_scudsp.c:359-360` / `388-389` : `if (bus < 0) return;` (silencieux). La classe B s'arrête à `0x05A00000+0x0051FFFF = 0x05F1FFFF`, donc exclut `0x05F80000` (registres VDP2), pourtant en B-bus.
- **PREUVE DOC** : `ST-097` §1.1 p. 2 : « VDP1, VDP2, and SCSP are connected to the B-Bus » ; §1.2 fig. 1.3 p. 4 : « VDP 2 Region 05F80000 H […] 288 byte » ; §4.3 p. 87 : transferts « from the D0-Bus to the DSP » via bus externe ; registre `RAO/WAO` p. 79.
- **IMPACT** : faible (les programmes DSP des jeux écrivent surtout en RAM son/WRAM ; un transfert vers registres VDP2 via DSP serait ignoré) ; un transfert vers une adresse hors classes disparaît sans signal.
- **CORRECTION** : étendre la classe B à toutes les régions B-bus (SCSP, VDP1/2, CRAM, registres VDP2 selon carte), signaler les adresses non mappées (IRQ/erreur ou au moins compteur de diagnostic), borner l'adresse selon `WAO<<2` ; effort S/M ; test : DMA DSP vers `0x05F80000` écrit le registre VDP2, adresse invalide observable.
- **RISQUE** : faible ; attention aux domaines par défaut si un jeu écrivait accidentellement hors zone et attendait l'ignorance.

#### SCU-07d — DMA DSP : compteur 0 provoque une boucle de 2^32 itérations (`do { } while (--count)`)
- **VERDICT : CONFIRMÉ** (défaut supplémentaire non relevé par l'audit)
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/saturn_scudsp.c:333-415` :
  ```c
  333    // Data transfer instruction, scu.inc DMAInstr.  A count of zero means 256 words.
  ...
  342    uint32_t count;
  ...
  352    } else {
  353        count = instr & 0xFFu;
  354    }
  ...
  361        do { ... } while (--count);
  ...
  390        do { ... } while (--count);
  ```
  `count` est `uint32_t` et n'est jamais forcé à 256 quand il vaut 0 : le premier tour s'exécute puis `--count` vaut `0xFFFFFFFF`, soit plus de 4 milliards de transferts (blocage).
- **PREUVE DOC** : `ST-097` §4.5 p. 133/134 (DMA command) : « The transfer word number register is a register for storing […]» Le manuel fixe un compteur 8 bits (0-255) ; le commentaire du code affirme 0 = 256, ce qui suppose au minimum une conversion ; dans tous les cas le comportement actuel (2^32) est faux.
- **IMPACT** : élevé si un programme DSP utilise un compteur 0 (au mieux 256 mots attendus, ici blocage) ; rares jeux mais plantage certain.
- **CORRECTION** : remplacer `do...while(--count)` par une boucle sur `count = (instr & 0xff) ? (instr & 0xff) : 256` (ou le comportement doc exact si 0 = 0 transfert), idem pour format 2 avec la donnée RAM ; effort S ; test : DMA count=0 (attendu 256 ou 0 selon doc/oracle) et borné.
- **RISQUE** : faible ; vérifier le comportement Saturnus/oracle pour 0 avant de choisir 256 vs 0.

#### SCU-07e — DMA DSP : pas de lecture (externe→RAM) dépend de `add_mode & 0x2` seulement
- **VERDICT : CONFIRMÉ** (défaut supplémentaire non relevé par l'audit)
- **PREUVE CODE** : `saturn_scudsp.c:356-387` :
  ```c
  357        uint32_t addr = (d->wao << 2) & 0x07FFFFFFu;
  358        const uint32_t step = (1u << add_mode) & ~1u;
  ...
  386        uint32_t addr = (d->rao << 2) & 0x07FFFFFFu;
  387        const uint32_t step = (1u << (add_mode & 0x2u)) & ~1u;
  ```
  En écriture (RAM→externe), `add_mode` 0..7 donne `step` 0,2,4,8,16,32,64,128 octets (mapping table §4.5). En lecture (externe→RAM), `(add_mode & 2)` ne vaut que 0 ou 2 → `step` 0 ou 4 seulement : les modes 1 (2 octets), 3 (8), 4 (16), 5 (32), 6 (64), 7 (128) sont faux (0 ou 4).
- **PREUVE DOC** : `ST-097` §4.5 p. 132 figure 4.8/4.9 et p. 133-136 : la même table « Add Mode Selections — 000 Address Add 0, 001 Address Add 1, […]» s'applique aux deux formats/directions (DMA D0,[RAM] et DMA [RAM],D0) ; le texte p. 133-136 précise pour le B-bus « 32bit data divided in half and written at intervals of 16bit X (0-64) ».
- **IMPACT** : moyen ; tout programme DSP qui lit une mémoire externe avec un add mode ≠ 0/2 (surtout le mode 1 ou 3) avance/écrase au mauvais rythme ; programmes usuels utilisent souvent add mode 1/2 ? À vérifier, mais défaut certain.
- **CORRECTION** : utiliser `const uint32_t step = (1u << add_mode) & ~1u;` pour les deux sens (en vérifiant que 0 correspond bien à l'absence d'avance, et que les unités sont en octets/2 octets selon doc) ; effort S ; test : pour chaque add_mode 0..7, deux mots écrits/lus et vérifier les adresses.
- **RISQUE** : faible à moyen ; corriger le sens lecture aligne sur la doc mais peut changer des programmes qui compensaient le bug (rare).

#### SCU-08a — PPAF.LE (bit15) charge le PC même pendant l'exécution (doc : interdit quand EX=1)
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_scudsp.c:528-541` :
  ```c
  528    case 0x80:   // program control: execute, step, pause, PC load
  529        if (value & (1u << 25)) d->paused = 1;
  530        else if (value & (1u << 26)) d->paused = 0;
  531        else if (value & (1u << 16)) d->execute = 1;
  ...
  540        if (value & (1u << 15)) d->pc = (uint8_t)value;
  ```
  Aucune condition `!dsp_running(d)` sur le chargement du PC ; le code affirme le faire même quand `execute=1`.
- **PREUVE DOC** : `ST-097` §3.3 p. 52 : « Program Counter Transfer Enable Bit (11 [bit 15]) LE (W) Lo […]»
- **IMPACT** : faible (les jeux chargent/relancent le DSP à l'arrêt) ; un code qui écrit LE pendant l'exécution voit un saut inattendu.
- **CORRECTION** : n'appliquer `d->pc = (uint8_t)value` que si `!d->execute` ; effort S ; test : écrire LE+PC avec EX=1 ne change pas le PC ; avec EX=0 le change.
- **RISQUE** : faible.

#### SCU-08b — PDA (`$88`, port d'adresse des données) accepté en écriture pendant l'exécution
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_scudsp.c:545-547` :
  ```c
  545    case 0x88:   // data RAM address port
  546        d->ra = (uint8_t)value;
  547        break;
  ```
  aucun test `!dsp_running(d)` ; alors que `case 0x84` (PPD) et `case 0x8C` (PDD) le font (`l.542-553`). Le port PDD en lecture (`saturn_scudsp.c:588-597`) teste bien `!dsp_running(d)`.
- **PREUVE DOC** : `ST-097` §3.3 p. 53 : « DSP Data RAM Address Port […] This sets the data RAM addres […]» ; §3.3 p. 54 (PDD lecture/écriture, « access is prohibited while the program is being executed »).
- **IMPACT** : faible ; un programme qui écrit le port d'adresse pendant l'exécution modifie le pointeur de données du DSP (effet inattendu).
- **CORRECTION** : entourer `case 0x88` de `if (!dsp_running(d))` ; effort S ; test : écrire PDA avec EX=1 ne change pas `d->ra`, avec EX=0 le change.
- **RISQUE** : faible.

#### SCU-08c — PR/EP (pause/reprise) agissent même quand EX=0, contrairement à la doc
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_scudsp.c:529-530` :
  ```c
  529        if (value & (1u << 25)) d->paused = 1;
  530        else if (value & (1u << 26)) d->paused = 0;
  ```
  Le code modifie `paused` sans vérifier `d->execute` ; de plus l'ordre de priorité EP (pause) avant PR (reprise) et avant EX (bit16) ne correspond pas aux conditions « when the program execute flag is 1 » / « does not change when execute flag is 0 ».
- **PREUVE DOC** : `ST-097` §3.3 p. 51 : « Execute Pause Reset Flag (1 [bit 26]) PR: When the program […]»
- **IMPACT** : faible (les programmes DSP sont contrôlés à l'arrêt ou avec EX=1) ; un état `paused=1` posé à l'arrêt puis EX=1 démarrerait en pause inattendue.
- **CORRECTION** : ne traiter PR/EP que si `d->execute` (ou après prise en compte de EX dans la même écriture) et respecter les conditions « ne change pas » ; effort S ; test : écrire EP/PR avec EX=0 ne change pas l'état ; avec EX=1 pause/reprise conformes.
- **RISQUE** : faible.

#### SCU-08d — Interruption DSP / statut : lecture `$80` efface V/END et IRQ ; step/pause conformes pour le reste ; « approximation » vague de l'audit
- **VERDICT : INCERTAIN**
- **PREUVE CODE** : `saturn_scudsp.c:568-583` :
  ```c
  573    if (off - 0x80 < 4) {
  574        const uint32_t st = ... | d->flag_v << 19 | d->flag_end << 18 | dsp_running(d) << 16;
  579        d->flag_v = 0;
  580        d->flag_end = 0;
  581        saturn_scu_dsp_clear_irq(s);
  ```
  et `dsp_misc` ENDI (`l.430-433`) pose END + IRQ ; `saturn_scudsp_write` step bit17 seulement si `!d->execute && !d->paused` (`l.539`) ; `saturn_scudsp_tick` (`l.490-510`).
- **PREUVE DOC** : `ST-097` §3.3 p. 51-52 : V « This flag is reset by the read out » ; E « This flag is reset by the read out » ; ES « The program executes 1 step if a 1 is written while the pro […]» ; §2.2 p. 33 (DSP-End interrupt). Le manuel ne décrit pas de « verrouillage matériel » supplémentaire au-delà des ports/prohibitions traitées en SCU-08a/b ; l'affirmation d'approximation n'est pas concrètement démontrée par l'audit.
- **IMPACT** : faible ; pas de divergence prouvée hors SCU-08a/b/c.
- **CORRECTION** : aucun changement sans test/oracle ; ajouter tests de lecture `$80` (V/END effacés, IRQ effacée), step en exécution ignoré, pause/reprise ; effort S.
- **RISQUE** : faible ; ne pas modifier l'effacement V/END qui est documenté.

#### SCU-09a — AIACK / interruptions externes A-bus : voir SCU-05c (doublon §5.3)
- **VERDICT : CONFIRMÉ** (doublon de SCU-05c ; décompté comme défaut unique dans le décompte final, voir note).
- **PREUVE CODE / DOC** : voir SCU-05c (`saturn_devices.c:150-152,201-202,216-238`, ST-097 §2.2 p. 27-28, §3.6 p. 61).
- **IMPACT / CORRECTION / RISQUE** : voir SCU-05c.

#### SCU-09b — DSTP/DSTA, AREF/ASR, RSEL/VER : doublons de SCU-02b/02c/05a/05b
- **VERDICT : CONFIRMÉ** (doublons ; décompté comme défauts uniques SCU-02b/02c/05a/05b).
- **PREUVE CODE / DOC** : voir SCU-02b (`saturn_devices.c:1230-1290` ; ST-097 §3.2 p. 47), SCU-02c (ST-097 §3.2 p. 48-50), SCU-05a (`sh2.c:460-500` ; ST-097 §3.6 p. 62-72), SCU-05b (ST-097 §3.7 p. 73).
- **IMPACT / CORRECTION / RISQUE** : voir ces entrées.

---

## 6. SMPC

Références : **ST-169-R1-072694** (*SMPC User's Manual*, rév. 1), §1.1-1.4 p. 3-9, §2.1 p. 12, §2.2-2.5 p. 13-47, §3.1-3.4 p. 48-103 ; **ST-162-R1-092994** (*SMPC I/F User's Manual*) ; **ST-TECH-42**, **ST-TECH-44**, **ST-TECH-45**.

### 6.1 Commandes système — entrée « MSHON … RESENAB/RESDISA » (audit : partiel)

#### SMPC-01a — MSHON `$00` sans effet propre : pas un défaut
- **VERDICT : RÉFUTÉ**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/saturn_devices.c:1136-1162` : `smpc_command` stocke le code dans OREG31, applique SF et le délai générique ; aucune action spécifique pour `0x00` (MSHON). Le SH-2 maître est actif dès le reset (`saturn_bus.c:150-160`), il n'existe pas de MSHOFF dans la liste des commandes.
- **PREUVE DOC** : `ST-169` §2.3 p. 21-22 : « NO. 1 MSHON Master SH-2 ON Code 00H — Function: Turns on master SH-2. » ; §1.1 p. 3 : à la mise sous tension, la console « operates with only the main CPU » (le maître est déjà allumé ; aucun état « master off » n'est défini ailleurs dans la liste §2.1 p. 12).
- **IMPACT** : nul ; commande sans effet observable quand le maître tourne déjà.
- **CORRECTION** : aucune (conserver OREG31=0x00 et le délai ; éventuellement journaliser). Test : OREG31=0x00 et SF retombe.
- **RISQUE** : aucun.

#### SMPC-01b — Durées d'exécution des commandes : 300 cycles maître par défaut, 92 horloges pour 4 commandes, au lieu de 30-70 µs documentés
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/saturn_devices.c:1157-1162` :
  ```c
  1157    // Saturnus smpc.cpp: RESENAB and RESDISA only pay the 92-clock dispatch.
  1158    const unsigned delay = command == 0x19u || command == 0x1au || command == 0x06u || command == 0x07u ? smpc_cycles(s, 92) : 300u;
  ...
  1161    s->state.smpc_done = s->state.cycles + delay;
  ```
  `smpc_cycles` (`l.1075-1078`) convertit 92 horloges SMPC (4 MHz) à ~620 cycles maître (26,95 MHz NTSC), soit ~23 µs ; les autres commandes (MSHON `$00`, SSHON `$02`, SSHOFF `$03`, NMIREQ `$18`, SETTIME `$16`, SETSMEM `$17`, CKCHG…) reçoivent 300 cycles maître, soit ~11,1 µs. `SNDON/SNDOFF` sont appliqués à `smpc_service` (`l.652`) et `RESENAB/RESDISA` à `l.650-651`, après ce délai.
- **PREUVE DOC** : `ST-169` §2.1 tableau 2.1 p. 12 : MSHON 30 µs, SSHON 30 µs, SSHOFF 30 µs, SNDON 30 µs, SNDOFF 30 µs, CDON 40 µs, CDOFF 40 µs, SYSRES 100 ms+α, CKCHG 100 ms+α, NMIREQ 30 µs, RESENAB 30 µs, RESDISA 30 µs ; §2.5 p. 46 : SETTIME max 70 µs ; §2.4 p. 43 : SETSMEM max 40 µs.
- **IMPACT** : faible à moyen ; un jeu qui attend la fin de SF avant de continuer voit la commande terminer 2,5 à 6 fois plus vite que sur console ; sur des séquences sensibles (SETTIME/SETSMEM/CKCHG, ou attente 30 µs avant un accès), le timing diffère ; les commandes dont l'effet est à la fin (SNDON/SNDOFF/RES) sont appliquées plus tôt.
- **CORRECTION** : remplacer les deux constantes par une table de durées issues de ST-169 tableau 2.1 (ou un modèle en horloges SMPC 4 MHz : 30 µs = 120 horloges, 40 µs = 160, 70 µs = 280, 100 ms = 400 000), en gardant les 92 horloges comme profil Saturnus si nécessaire ; effort M, dépendance `smpc_cycles`/horloge SMPC ; test vérifier la durée de chaque commande par rapport aux minima/maxima (en tenant compte des collisions RTC) ; risque : élevé pour les films TAS (les timings Saturnus mesurés sont dans §13.1) ; prévoir profil de compatibilité.

#### SMPC-02a — CDON `$08` / CDOFF `$09` absents : le bloc CD n'est jamais éteint/rallumé
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_devices.c:1127-1215` (`smpc_command`) ne contient aucune branche `0x08`/`0x09` ; `saturn_cd_reset`/`saturn_cd_write` n'ont pas d'état « CD on/off » ; `saturn_cd` reste toujours accessible. OREG11 bit6 (CDRES) est forcé à 0 (`saturn_devices.c:1069`).
- **PREUVE DOC** : `ST-169` §2.3 p. 27-28 : « NO. 6 CDON CD ON Code 08H — Turns on CD ; NO. 7 CDOFF CD OF […]» ; §1.1 p. 3 tableau 1.1 : « CD Block ON Status » au power-on ; §2.4 p. 40 : OREG11 bit6 CDRES (System Status 2).
- **IMPACT** : faible à moyen ; les jeux qui coupent le bloc CD (mode économie, changement de disque logiciel, lecteur CD) ne voient pas le changement ; après CDOFF, le bloc répond encore ; les jeux qui lisent OREG11 CDRES voient 0 constant.
- **CORRECTION** : ajouter un état `cd_on` dans `SaturnCd`, géré par `smpc_command` (CDON réveille le bloc, CDOFF l'éteint et invalide/vide le buffer DRAM selon doc, transition de statut), exposer CDRES dans OREG11 ; effort M, dépendance bloc CD/état ; test : CDOFF → accès CD inactif/STATUS NODISC ou OFF, CDON → reprise ; OREG11 bit6.
- **RISQUE** : faible à moyen ; si des jeux envoient CDOFF par routine BIOS puis relisent le CD, le comportement changera ; vérifier les films/traces CD.

#### SMPC-03a — SYSRES `$0D` absent : pas de reset général
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : aucune branche `0x0D` dans `smpc_command` (`saturn_devices.c:1127-1215`) ; `smpc_command` applique seulement le délai générique et OREG31 ; `saturn_reset` n'est appelé qu'à l'ouverture (`saturn_image.c:431`, `saturn_bus.c:136`).
- **PREUVE DOC** : `ST-169` §2.3 p. 29 : « NO. 8 SYSRES Entire System Reset Code 0DH — Resets the enti […]» ; §2.4 p. 40-41 : OREG31=$0D, OREG0..10 etc.
- **IMPACT** : moyen ; un jeu/logiciel qui appelle SYSRES (retour menu/redémarrage ou routine BIOS) ne redémarre pas ; les jeux qui passent par le boot ROM/HLE `SYS_RESET` peuvent aussi être affectés selon chemin ; sinon les jeux normaux n'envoient pas SYSRES.
- **CORRECTION** : sur commande `0x0D`, après publication OREG31, effectuer reset global (conserver backup RAM/SMEM/EEPROM/RTC batterie et état hors reset, réinitialiser CPU/SCU/VDP/SCSP/CD/SMPC selon séquence de puissance, PC/SP vecteurs BIOS), durée 100 ms ; effort M/L, dépendance `saturn_reset` et HLE ; test : commande SYSRES → état post-reset et reprise BIOS.
- **RISQUE** : élevé sur les états/snapshots et la synchronisation ; ne pas confondre avec reset au démarrage ; vérifier que les sauvegardes restent.

#### SMPC-03b — NMIREQ `$18` absent : NMI au maître jamais délivré
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : aucune branche `0x18` dans `smpc_command` (`saturn_devices.c:1127-1215`) ; `master_nmi_pending = 1` n'est posé que dans `saturn_smpc_service` pour CKCHG (`saturn_devices.c:673-675`), et remis à 0 par le HLE legacy (`saturn_hle_sys.c:540`).
- **PREUVE DOC** : `ST-169` §2.3 p. 32 : « NO. 11 NMIREQ NMI Request Code 18H — Sends NMI request to m […]» ; §2.2 p. 12 : type A « resets the master SH-2 after command issue or changes to ex […]».
- **IMPACT** : faible à moyen ; un jeu qui utilise NMIREQ (rare ; plutôt reset/bouton panneau) n'obtient pas de NMI ; un logiciel de dev/test de NMI non plus.
- **CORRECTION** : dans `smpc_command`/`smpc_service`, pour `0x18`, poser `master_nmi_pending=1` après le délai (sans tenir compte de RESDISA), uniquement pour le maître ; effort S, dépendance NMI `sh2.c:1858-1870` ; test : commande 0x18 → vecteur 11 pris, SR masque à F, même si RESDISA ; OREG31.
- **RISQUE** : faible ; vérifier que les jeux qui envoient NMIREQ sans handler ne bouclent pas (NMI est une vraie exception doc).

#### SMPC-03c — L'audit affirme que le HLE expose le bouton reset via `saturn_hle_sys.c:540` : FAUX
- **VERDICT : RÉFUTÉ**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/saturn_hle_sys.c:538-545` :
  ```c
  538 int saturn_hle_svc_legacy_420(Saturn *s, SaturnHle *h)
  539 {
  540     s->state.master_nmi_pending = 0;
  541     s->sh->cpu.r[0] = 0;
  542     if (h) h->events++;
  543     return HLE_RETURN_NORMAL;
  544 }
  ```
  Cette ligne **efface** un NMI en attente (service HLE de clear), elle ne pose jamais de NMI ; aucun autre code du runtime ne fait `master_nmi_pending = 1` hors CKCHG (`saturn_devices.c:674`). Le bouton reset n'est pas simulé dans ce cœur.
- **PREUVE DOC** : `ST-169` §2.3 p. 33-34 : « RESENAB […] In SATURN, NMI is generated when the main unit […]» ; « RESDISA […] The reset switch is only shown by the SR (statu […]» Le rôle du HLE n'est pas documenté par Sega, mais la ligne 540 contredit le commentaire de l'audit.
- **IMPACT** : nul pour le point visé (correction de l'audit) ; l'absence réelle d'événement bouton reset est traitée en SMPC-03d.
- **CORRECTION** : corriger l'audit ; si l'on veut simuler le bouton reset, ajouter un événement hôte qui pose `master_nmi_pending` si `!smpc_reset_disabled`, ou déclenche reset global ; effort S.
- **RISQUE** : faible.

#### SMPC-03d — Reset matériel global absent (bouton reset / reset WDT / séquence de puissance)
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_reset` (`saturn_bus.c:136-183`) n'est appelé qu'à l'initialisation/chargement d'image ; aucun point d'entrée runtime pour le bouton reset ; `smpc_reset_disabled` (`saturn_devices.c:440`) n'est jamais utilisé pour masquer un événement NMI réel (seulement rapporté dans OREG0 `l.1065`) ; reset WDT absent (SH2-08a).
- **PREUVE DOC** : `ST-169` §1.1 p. 3 : « The SMPC manages SATURN system reset control when the power […]» ; §2.3 p. 33-34 (RESENAB/RESDISA, NMI bouton panneau) ; `ST-162-R1` séquence de boot.
- **IMPACT** : faible à moyen ; un jeu qui attend un reset matériel (bouton panneau simulé, WDT) ne l'obtient pas ; sur console sans bouton dans l'émulateur, impact jeu nul sauf WDT reset.
- **CORRECTION** : ajouter un chemin `saturn_machine_reset` (conserver sauvegardes/SMEM/RTC, réinitialiser le reste) déclenché par bouton hôte/WDT/SYSRES ; effort M/L, dépendance SH2-08a/SMPC-03a ; test : reset préserve backup/RTC et relance le BIOS.
- **RISQUE** : moyen ; réinitialiser correctement sans casser les sauvegardes/états sauvegardés.

### 6.2 Périphériques, INTBACK et mode direct

#### SMPC-04a — CKCHG : durée 3 VBlank (~50 ms) au lieu de « 100 ms + » : écart volontaire Saturnus
- **VERDICT : SANS OBJET** (écart volontaire documenté, mesuré sur Saturnus, §13.1)
- **PREUVE CODE** : `saturn_devices.c:1177-1206` (commentaires « Saturnus smpc.cpp: the command waits for three VBlank-in edges » ; `smpc_done = cycles + (frame - phase) + ... * frame`) ; `SATURN_SMPC_CKCHG352/320` (`saturn_devices.h:6-9`).
- **PREUVE DOC** : `ST-169` §2.3 p. 30-31 : CKCHG352/CKCHG320 « Execution Time 100 msec + » ; « When clock change routine is called, all LSI will become as […]»
- **IMPACT** : faible (délai ~50 ms au lieu de ≥100 ms) ; les jeux ne mesurent pas 100 ms exactement, sauf tests ; synchronisation des films TAS calée sur Saturnus.
- **CORRECTION** : conserver le comportement Saturnus par défaut ; proposer une option « doc » à 100 ms si nécessaire ; test documentant la durée.
- **RISQUE** : élevé si modifié (tous les changements de résolution des films TAS).

#### SMPC-04b — CKCHG : reset incomplet des LSI et VRAM conservée contrairement à la doc
- **VERDICT : CONFIRMÉ** (défaut supplémentaire non relevé)
- **PREUVE CODE** : `saturn_devices.c:1183-1206` :
  ```c
  1183        memset(s->state.vdp2_regs + 0x00, 0, 2);    // TVMD
  1184        memset(s->state.vdp2_regs + 0x0e, 0, 2);    // RAMCTL
  1185        memset(s->state.vdp2_regs + 0x20, 0, 2);    // BGON
  1186        s->sh->irq_pending = 0;
  1187        s->state.scu_isource = 0;
  1188        poke32(s, SCU_IMS, 0xbfff);
  ```
  La séquence arrête l'esclave et le son (`l.1180-1181`) mais ne réinitialise ni VDP1 (VRAM/registres), ni les registres SCU/SCSP complets, ni VRAM (qui reste intacte), ni `s->state.vdp1_regs` ; cf. `saturn_hle_sys.c:100-115` qui ne fait qu'écrire quelques registres SMCP/SCU/VDP2 avant de forcer `saturn_smpc_set_clock`.
- **PREUVE DOC** : `ST-169` §2.3 p. 30-31 : « VDP1, VDP2, SCU, SCSP: Default value during power on. […] S […]»
- **IMPACT** : faible à moyen ; un jeu qui bascule 320↔352 puis redessine sans réinitialiser VDP1/VRAM peut voir des résidus contrairement à la console ; comme le BIOS refait l'init vidéo en pratique, impact limité aux jeux qui changent la résolution en cours de jeu.
- **CORRECTION** : lors de CKCHG, réinitialiser VDP1/registres, SCU, SCSP, VDP2 complets (garder CD, WRAM, sauvegardes) et vider/ne pas garantir VRAM ; attention au profil Saturnus si celui-ci conserve VRAM ; effort M, dépendance reset des blocs ; test : changer 320→352, vérifier VRAM non conservée et registres par défaut.
- **RISQUE** : moyen ; les jeux qui s'appuient sur la VRAM conservée par Saturnus/BizHawk pourraient régresser ; tester les films.

#### SMPC-05a — SETTIME/SETSMEM : format BCD, cold reset et persistance conformes
- **VERDICT : RÉFUTÉ** (l'audit les donne « conforme » ; seule la durée d'exécution est en SMPC-01b)
- **PREUVE CODE** : `saturn_devices.c:437-439` (`cold_clock = {0x19,0x93,0x5c,0x31,0x23,0x59,0x59}`), `l.1147-1155` (copie des 7 octets BCD SETTIME et des 4 octets SMEM), `l.488-517` (comptage BCD, semaine, année bissextile), `saturn_nvram.c:30-80` (persistance smem/rtc/backup).
- **PREUVE DOC** : `ST-169` §2.5 p. 45-46 : « The time is initialized to "12/31/93 Friday 23:59:59" and t […]» ; formats IREG0-6 BCD (année 4 chiffres, jour+mois, etc.) ; §2.4 p. 43-44 SETSMEM IREG0-3 → SMEM1-4, 4 octets batterie.
- **IMPACT** : nul ; horloge et réglages corrects.
- **CORRECTION** : aucune (hors durée SMPC-01b) ; test existant `saturn_pad` (SETTIME, STR, 29/02/1996, jour de semaine) ; risque nul.

#### SMPC-06a — INTBACK : seuls le pad digital (ID `$02`), le 3D pad (ID `$16`) et le port vide `$F0` existent ; souris, clavier, multitap, stick analogique standard et manettes Mega Drive 3/6 boutons absents
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/saturn_devices.c:1018-1038` (`smpc_peripherals`) :
  ```c
  1024    for (unsigned port = 0; port < 2; port++) {
  1025        if (!port_enabled(s, port)) continue;
  1026        const int analog = !port && s->state.intback_latch3d;
  1027        const unsigned b = s->state.intback_latch[port];
  1028        if (port == 0 || (b & 0x8000u)) {              // Digital pad: ID 0x02, two bytes, no multitap
  1029            OREG(0xf1); OREG(analog ? 0x16 : 0x02);
  ...
  1033                for (unsigned i = 0; i < 4; i++) OREG(s->state.intback_latch_axes[i]);
  1034        } else OREG(0xf0);
  ```
  Aucun émetteur pour `0xE3` (souris), `0x34` (clavier), ID analogique standard, ID Mega Drive, SEGA Tap ID0, 6P Multitap ID1 ; seuls `0xF1`/`0xF0`, `0x02`, `0x16` existent.
- **PREUVE DOC** : `ST-169` §3.2-3.3 p. 76-85 : tableaux 3.10 « SATURN Digital Device Standard Format », 3.11 « SATURN Analog Device Standard Format », 3.12 « SATURN Pointing Device Standard Format », 3.13 « SATURN Keyboard Device Standard Format », 3.14/3.15 « Mega Drive 3/6-Button PAD Data Format in SMPC Control Mode », 3.16 « SATURN Mouse Data Format in SMPC Control Mode », 3.17/3.18« SEGA Tap Port Status / SATURN Standard PAD », 3.19 « SATURN Analog Joystick Data Format in SMPC Control Mode », 3.20 « SATURN Keyboard Data Format in SMPC Control Mode » ; `ST-TECH-44.txt` p. 1 : souris « Saturn peripheral ID = E3H » ; `ST-TECH-45.txt` p. 1 : clavier « Saturn peripheral ID = 34H ».
- **IMPACT** : moyen ; jeux à la souris (Shuffle? Panzer Dragoon? quelques jeux), clavier, multitap (bomberman-like), volant/stick analogique ou manettes MD non reconnus ; la majorité des jeux au pad digital fonctionnent.
- **CORRECTION** : ajouter un modèle de périphériques par port (type, IDs, données, axes, boutons, taps) alimenté par l'hôte et émettre les formats SMPC/INTBACK correspondants dans `smpc_peripherals` ; effort L, dépendance entrées hôte et seau INTBACK ; test `saturn_pad` étendu : souris E3/3 octets, clavier 34/4 octets, standard analog, MD3/MD6, SEGA Tap ID0 4 ports, 6P Multitap ID1 6 ports ; risque : moyen (states/entrées, taille de rapport, comportement des jeux).
- **RISQUE** : moyen ; l'ajout de nouveaux IDs change les octets OREG et peut casser les jeux qui ne testent que les ID actuels si la détection par défaut change.

#### SMPC-06b — Port status figé `$F1` (1 connecteur) : pas de multitap/6P/SEGA Tap ni de port 2 dynamique
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_devices.c:1028` : `OREG(0xf1)` est constant pour un port actif ; `l.1034` écrit `0xf0` pour port 2 vide ; aucun ID multitap (0/1) ni nombre de connecteurs 4/6 ; `port_enabled` (`l.1013-1016`) ne gère que les modes 15/255/0 par port, pas de tap interne.
- **PREUVE DOC** : `ST-169` §3.1 p. 67-68 : tableau 3.5 « Number of Connectors : 0H Not connected / SMPC UNKNOWN, 1H […]» ; tableau 3.6 « Multitap ID : FH directly/not connected, 0H~EH multitap, MD-PID unknown » ; tableau 3.7 « SEGA Tap — Multitap ID 0H — Number of Connectors 4H ; SATUR […]» ; figure 3.14 port status bits 7-4 Multitap ID, bits 3-0 Number of Connectors.
- **IMPACT** : moyen ; jeux utilisant le multitap (Bomberman, sports, etc.) voient un seul connecteur et ne lisent pas les taps ; jeux qui testent la présence de ports via port status simplifié.
- **CORRECTION** : modéliser la topologie des ports (périphérique direct ou tap avec N sous-périphériques), émettre le port status `(tap_id<<4)|count`, les données de chaque sous-périphérique dans l'ordre, gérer le mode 15/255 octets et NPE/CONTINUE ; effort L, dépendance SMPC-06a ; test : port status F1/F4/16/F0 pour direct/SEGA Tap/6P/vide, rapports multi-taps.
- **RISQUE** : moyen ; taille des rapports et CONTINUE changent ; nécessite tests jeu.

#### SMPC-06c — INTBACK status : écrit un 17e octet OREG16 non documenté
- **VERDICT : CONFIRMÉ** (défaut mineur non relevé)
- **PREUVE CODE** : `saturn_devices.c:1061-1072` :
  ```c
  1061    static void smpc_status(Saturn *s, int peripherals_follow)
  1062    {
  1063        uint8_t *o = &s->state.smpc[0x21];
  1064        unsigned n = 0;
  1065        o[2 * n++] = ... STE/RESD;           // OREG0
  1066        for (RTC 7 octets) o[2*n++] ...      // OREG1-7
  1068        o[2 * n++] = 0xff;                   // OREG8
  1069        o[2 * n++] = smpc_area_code(s);      // OREG9
  1070        o[2 * n++] = 0x34 | dot ;            // OREG10
  1071        o[2 * n++] = 0x00;                   // OREG11
  1072        for (4 SMEM) o[2 * n++]              // OREG12-15
  1072        o[2 * n++] = 0x00;                   // OREG16 (non documenté)
  ```
  Le dernier `o[2*n++] = 0x00` (n=16) écrit dans OREG16 (`0x41`), qui n'est pas défini dans le paramètre de résultat statut.
- **PREUVE DOC** : `ST-169` §2.4 p. 39-41 : le paramètre de résultat du statut INTBACK s'arrête à OREG15 (`OREG15 2010003FH SMEM4 Saved Data`), puis passe directement à OREG31 (`2010005FH` commande) ; aucune définition d'OREG16 dans le statut.
- **IMPACT** : faible/nul ; OREG16 est écrasé à 0 lors de chaque statut, ce qui peut effacer une donnée de périphérique si un jeu l'utilise hors protocole ou s'il combine statut/périphérique.
- **CORRECTION** : supprimer l'écriture de l'octet 16 (n=16) dans `smpc_status` ; effort S ; test : lire OREG16 avant/après INTBACK statut seul, vérifier conservation.
- **RISQUE** : faible ; vérifier si un jeu/test attend ce 0.

#### SMPC-06d — OREG11 (CDRES) reste 0 en permanence
- **VERDICT : INCERTAIN** (défaut réel d'absence de mise à jour, mais la polarité/attendu exact de CDRES n'est pas clairement établi par la doc)
- **PREUVE CODE** : `saturn_devices.c:1071` `o[2 * n++] = 0x00;` (OREG11) ; aucun code ne change ce bit selon CDON/CDOFF (absents).
- **PREUVE DOC** : `ST-169` §2.4 p. 40 : « OREG11 20100037H — System Status 2 (Status of Control Signa […]» ; §1.1 p. 3 tableau 1.1 : « CD Block ON Status » au power-on.
- **IMPACT** : faible ; jeux qui testent CDRES pour savoir si le bloc CD est sous tension pourraient lire 0 (interprété ON ou OFF selon polarité) ; couplé à SMPC-02a.
- **CORRECTION** : définir CDRES=1 quand le bloc CD est alimenté (ou selon mesure matérielle) et le mettre à jour avec CDON/CDOFF ; effort S, dépendance SMPC-02a ; test lecture OREG11 bit6 après CDON/CDOFF.
- **RISQUE** : faible.

#### SMPC-07a — Mode direct SH-2 des ports (DDR/PDR/IOSEL/EXLE, protocole série) absent ; ports en mémoire passive
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_bus.c:43,61` mappe 128 octets SMPC en tableau `smpc[0x80]` ; `saturn_devices.c:1235-1252` ne traite que COMREG `$1F`, SF `$63`, IREG0 `$01` (CONTINUE/BREAK) ; `DDR1/2`, `PDR1/2`, `IOSEL1/2`, `EXLE1/2` (offsets `0x71..0x7F` dans ST-169) sont simplement stockés/lus, aucune broche, aucun bit TH/TR/TL, aucun protocole trame.
- **PREUVE DOC** : `ST-169` §1.4 p. 7-9 : « SH-2 direct mode » registres PDR1/PDR2, DDR1/2, IOSEL1/2, EXLE1/2 ; §3.4 p. 86-103 : formats et séquences de protocole série direct pour pad, MD3/6, souris, tap, stick analogique, clavier, 6P multitap ; `ST-TECH-42.txt` : « Use of the SH2's direct mode is prohibited — Always use the […]»
- **IMPACT** : nul pour les jeux conformes à ST-TECH-42 (INTBACK) ; moyen pour Virtua Gun (explicitement cité) et debug/cartdev ; tout jeu qui lit PDR directement obtient des valeurs inertes.
- **CORRECTION** : implémenter le port série direct : DDR/PDR/IOSEL/EXLE, échantillonnage TH/TR, réponses TL, protocoles par périphérique ; effort L, dépendance SMPC-06a et entrées ; test : séquence directe Virtua Gun/pad, TH/TR/TL et PDR.
- **RISQUE** : moyen ; ne pas interférer avec le mode SMPC/INTBACK ; état séparé par port.

### 6.3 RTC et reset

- **RTC** (`saturn_devices.c:437-439, 488-517, 731-734`, `saturn_nvram.c`) : conforme `ST-169` §2.5 p. 45-47 et §1.1 p. 3 (cold reset 12/31/93 Friday 23:59:59, incrément BCD, persistance). Pas de défaut retenu (l'heure dépend du temps émulé, choix documenté §13.1/README).
- **SETTIME/SETSMEM** : conformes (voir SMPC-05a), seule la durée est en SMPC-01b.

---

## 7. Bloc CD

Références : **ST-162-062094** (*System Library User's Guide*), §3 p. 27-32, §4 p. 33-40, §5 p. 41-49, §6 p. 50-54, §7 p. 55-70, §8.2 p. 76+ ; **ST-136-R2-093094** ; **ST-040-R4-051795** ; `saturn_cd.c`.

### 7.1 Registres, HIRQ et protocole

#### CD-01a — HIRQREQ : la doc a 14 bits utiles (0-10 + MPEG 11-13), le code 11 + un bit MPED isolé ; MPEG bits 12-13 absents
- **VERDICT : CONFIRMÉ** (et correction d'une imprécision de l'audit qui annonce « 11 bits documentés »)
- **PREUVE CODE** : `m0boy/targets/saturn/runtime/saturn_cd.c:19-30` :
  ```c
  19 #define HIRQ_CMOK 0x0001u
  ...
  27 #define HIRQ_ECH ... // (bits 0-10 jusqu'à SCDQ 0x0400)
  28 #define HIRQ_MPED 0x0800u
  ...
  30 #define HIRQ_EFLS 0x0200u
  ```
  `hirq` est `uint16_t` dans `SaturnCd` (`saturn.h:90-125`) ; bit 11 MPED défini mais aucun bit 12/13 (MPEG other).
- **PREUVE DOC** : `ST-162` §3.1 p. 28 : « bit 0 CMOK, bit1 DRDY, bit2 CSCT, bit3 BFUL, bit4 PEND, bit […]» ; §3.1 p. 27 table 3.1 (MPEGRGB register).
- **IMPACT** : faible à nul sans carte MPEG (les bits MPEG restent à 0) ; avec carte MPEG, bits 11-13 manquants.
- **CORRECTION** : compléter le champ MPEG (bits 11-13) et les causes associées, ou déclarer explicitement carte MPEG absente ; effort S (bits) / L avec le module MPEG, dépendance CD-01b ; test : lecture HIRQ après commande MPEG/erreur, bits 11-13.
- **RISQUE** : faible.

#### CD-01b — MPEGRGB et module MPEG absents
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_cd.c` n'a aucune adresse/lecture de MPEGRGB (`0x05880000`? hors tables) ; `saturn_cd_read/write` (`l.1234-1349`) ne gèrent que HIRQ/HIRQMSK/CR1-4/port données ; `command` n'a pas de commandes MPEG ;
- **PREUVE DOC** : `ST-162` §3.1 p. 29 : « MPEG Register (MPEGRGB) — This register is for transferring […]» ; §3.1 p. 27 table 3.1 (MPEGRGB R).
- **IMPACT** : faible ; très peu de jeux Saturn utilisent la carte MPEG (Video CD, quelques FMV) ; jeux standards non concernés.
- **CORRECTION** : si carte MPEG simulée, ajouter registre MPEGRGB + décodage MPEG + HIRQ MPEG ; effort L, dépendance image/décodage MPEG ; test : lecture RGB d'une trame MPEG.
- **RISQUE** : faible.

#### CD-01c — « Port DATATRNS lisible seulement en flux » : pas un écart documenté
- **VERDICT : SANS OBJET**
- **PREUVE CODE** : `saturn_cd.c:1328-1349` (`saturn_cd_data_byte`) : si `xfer_kind == 2` (inline TOC/FileInfo), lit `inline_buf[xfer_pos++]` ; si `1` (secteur), lit le disque à partir du FAD bufferisé ; sinon retourne 0 ; les adresses `SATURN_CD_DATA 0x05818000` et `SATURN_CD_DATA16 0x05898000` sont traitées (`saturn_cd_is_data_port`, `l.1355-1359`).
- **PREUVE DOC** : `ST-162` §3.1 p. 27 : « Data Transfer Register (DATATRNS) — When transferring data, […]» ; §3.4 p. 32 : le transfert n'est valide qu'après DRDY et se termine par DataEnd ; hors transfert, la FIFO n'a pas de contenu défini.
- **IMPACT** : nul (le code implémente le FIFO pour les transferts ; le retour 0 hors flux est raisonnable et non contredit par la doc).
- **CORRECTION** : aucune ; ajouter un test FIFO (lecture 32/16 bits, avance `xfer_pos`, fin de flux) si nécessaire.
- **RISQUE** : aucun.

#### CD-02a — DCHG (changement de disque / ouverture plateau) jamais généré hors reset
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_cd.c:1278-1279` (`saturn_cd_reset`) `cd->hirq = 0x0be1u;` (pose DCHG une seule fois au reset) ; aucune autre occurrence de `HIRQ_DCHG` dans `saturn_cd.c` ; aucun état de plateau/disque amovible.
- **PREUVE DOC** : `ST-162` §3.1 p. 28 : « DCHG (bit 5) : Disk exchange — 1 = Disk has been exchanged (tray has been opened) » ; §8.2 p. 79 (CDC_CdOpen) : « When the tray is opened, DCHG of the interrupt factor regis […]»
- **IMPACT** : faible ; les jeux ne changent pas de disque en cours de partie sauf cas multi-disques ou lecteur CD ; la détection d'insertion/éjection logicielle est absente.
- **CORRECTION** : ajouter un événement hôte ouvrir/fermer plateau/insérer disque déclenchant DCHG et EFLS avant le statut OPEN, puis transition NODISC/TOC/PAUSE ; effort M, dépendance CD-05a/état disque ; test : éjection → DCHG+EFLS, insertion → NODISC puis TOC.
- **RISQUE** : faible à moyen ; les jeux qui lisent DCHG au boot pourraient voir un changement si le reset est modifié ; préserver le DCHG initial.

#### CD-02b — ECPY (fin de copie) jamais levé / commandes copie-déplacement absentes
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : aucune occurrence de `HIRQ_ECPY` hors définition (`saturn_cd.c:25`) ; `command` (`l.711-1019`) n'a pas de cas Copy/Move/Write Sector Data (`0x64`? doc) ; le bloc `default` compte `unhandled`.
- **PREUVE DOC** : `ST-162` §3.1 p. 28 : « ECPY (bit 8) : Copy end — 1 = stop execution of copy and move between buffer » ; §8.2 p. 96-97 : `CDC_CopySctData`, `CDC_MoveSctData`, `CDC_PutSctData` ; `ST-162` §5.3 p. 45 (connectors copie/déplacement).
- **IMPACT** : faible ; fonctions de copie/déplacement de secteurs dans le buffer rarement utilisées par les jeux (utilitaires/lecteurs).
- **CORRECTION** : implémenter les commandes copie/déplacement/écriture de secteurs et lever ECPY en fin, avec GetCopyErr ; effort L, dépendance modèle partitions/filtres ; test copie entre partitions, ECPY et erreur buffer plein.
- **RISQUE** : faible.

#### CD-02c — L'audit dit « DRDY sur … Read File » : inexact
- **VERDICT : RÉFUTÉ**
- **PREUVE CODE** : `saturn_cd.c:719-734` (`case 0x74 Read File`) appelle `stream_begin(..., count, 1)` et `respond_status(s)` ; aucun `delayed_hirq(s, ..., HIRQ_DRDY)` dans ce cas ; DRDY n'est posé que pour Get TOC (`l.751`), Get File Info (`l.699`), Get Sector Data/Get then Delete (`l.960`), Get File Info etc.
- **PREUVE DOC** : `ST-162` §8.2.8 p. 94-95 `CDC_ReadFile` : « Reads the designated file. The read destination selector is […]» — pas de transfert hôte dans Read File ; le transfert hôte se fait ensuite par Get Sector Data après DRDY (`§3.4 p. 32`). Le DRDY concerne la préparation d'un transfert de données vers l'hôte, pas la lecture disque→buffer.
- **IMPACT** : nul ; l'absence de DRDY sur Read File est conforme à la sémantique des fonctions.
- **CORRECTION** : aucune ; corriger l'audit. Test : Read File ne pose pas DRDY, EFLS en fin de lecture, puis Get Sector Data pose DRDY.
- **RISQUE** : aucun.

#### CD-03a — Modèle de seek Saturnus optionnel (référence films) : écart volontaire documenté
- **VERDICT : SANS OBJET** (le modèle matériel par défaut est documenté 500 ms ; le modèle Saturnus est une option de compatibilité TAS)
- **PREUVE CODE** : `saturn_cd.c:299-371` (`seek_time`, `seek_is_reference`) ; `l.1249-1259` (`saturn_cd_clock_changed`) ; `l.1238-1242` (`saturn_cd_set_reference_seek`) ; commentaire `l.333-345` : modèle matériel 90000 secteurs/500 ms, modèle Saturnus 256000 + 4×secteur + course.
- **PREUVE DOC** : `ST-162` §3.3 p. 31 : rapports périodiques 13,3 ms vitesse standard / 6,7 ms double / 16,7 ms à l'arrêt ; §4.1 p. 33-39 (transitions de statut) ; le code cite le *Sega Saturn Overview Manual* §3.6 tableau 3.10 (seule la borne 500 ms est documentée dans un autre manuel non fourni). `ST-162` ne donne pas de formule de seek exacte.
- **IMPACT** : nul en mode défaut (matériel) ; les films enregistrés sous Saturnus nécessitent le modèle optionnel.
- **CORRECTION** : aucune ; conserver le défaut matériel et l'option `saturn_cd_set_reference_seek` documentée §13.1 ; test existant `saturn_cd` vérifie 500 ms ±1 trame et le modèle Saturnus.
- **RISQUE** : élevé si l'on supprime le modèle référence (casse les films TAS) ; ne pas changer le défaut.

### 7.2 Commandes et états

#### CD-04a — « Variantes de statut courant/périodique/défaillant » : en réalité GetCurStat = commande 00, GetPeriStat = rapport périodique, GetLastStat = valeur mémorisée côté logiciel
- **VERDICT : RÉFUTÉ**
- **PREUVE CODE** : `saturn_cd.c:735` `case 0x00: respond_status(s);` (statut courant sur commande 0x00) ; `l.182-186` `respond_periodic_status` (CR1 bit13 0x2000, mis à jour par `cd_advance_events` à `report_cycles` `l.1068-1081` et sur événements) ; aucune commande 0x00 « last » distincte nécessaire.
- **PREUVE DOC** : `ST-162` §8.2.1 p. 76 : `CDC_GetCurStat` : « Issues the get command of CD status information for the CD […]» ; `CDC_GetLastStat` : « Gets CD status information for the previous CD block comman […]» (donc valeur logicielle de la bibliothèque, pas une commande du bloc CD) ; `CDC_GetPeriStat` : « Gets CD status information through periodic response. […] S […]» ; §3.3 p. 31 « Periodic response is a response that returns with the commu […]»
- **IMPACT** : nul ; le code fournit bien le statut courant (commande 0x00) et le rapport périodique ; « last » est hors bloc CD.
- **CORRECTION** : aucune ; corriger l'audit. Test éventuel : comparer CR1 bit13 sur rapport périodique et sur commande 00.
- **RISQUE** : aucun.

#### CD-04b — Sous-code Q/RW absent : SCDQ posé périodiquement sans données réelles, commandes Get Subcode Q/RW absentes
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_cd.c:1068-1081` (rapport périodique pose `HIRQ_SCDQ` au rythme des secteurs/rapports sans lire de sous-code) ; `command` (`l.711-1019`) n'a pas de gestion des commandes de lecture du sous-code (Q/RW) ; `default` les compte `unhandled` ; `stream_fill`/`route_sector` ne lisent que les 2048 octets de données, pas les 96 octets de sous-code.
- **PREUVE DOC** : `ST-162` §4.3 p. 39-40 : « The subcode Q is updated for each frame (one sector). The S […]» ; §8.2.3 p. 85 : `CDC_TgetScdQch` « Gets subcode Q channel information (10 bytes other than CRC) », `CDC_TgetScdRwch` « Gets subcode R~W information (1 pack of 24 bytes) » ; §7.2.5 p. 61-62 format des blocs Q/RW.
- **IMPACT** : faible à moyen ; jeux CD+G (karaoké), jeux de rythme/lecteurs CD utilisant le sous-code, jeux qui synchronisent sur le sous-code Q ; la musique CD-DA elle-même est lue (secteurs audio via `saturn_cdda_sector`), mais pas le sous-code.
- **CORRECTION** : lire les 96 octets de sous-code par secteur (image 2352/2448 ou fichier), décoder Q (CRC, TNO/idx/P_FAD/Q_FAD) et R~W (paquets 24 octets, buffer 23 packs), exposer les commandes de lecture et ne poser SCDQ que quand une vraie Q est disponible ; effort L, dépendance lecteur CD/image, `saturn_cd` ; test : secteur CD-DA avec sous-code Q connu, vérifier TNO/FAD et pack RW.
- **RISQUE** : faible à moyen ; ajouter la lecture sous-code ne change pas les jeux sans sous-code, mais changer la fréquence SCDQ peut affecter les jeux qui l'utilisent comme timing.

#### CD-05a — Initialisation `$04` : ni ouverture/fermeture plateau, ni attente de spin-up, ni états OPEN/NODISC réels
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_cd.c:768-792` `case 0x04`: `reset_selectors(cd, 0xd4)`, `device_filter=0`, remise des transferts, statut `ST_PAUSE`/`ST_NODISC`, FAD 150 (ou conservé mode référence), pas de tray, pas de spin-up, `respond_status` ; `stream_fill`, `pickup_period` supposent le disque déjà prêt ; `startup_cycles` n'est initialisé qu'à `saturn_cd_reset` (`l.1266-1284`).
- **PREUVE DOC** : `ST-162` §4.1 p. 33-36 (figures 4.1/4.2) : états `OPEN → NODISC → STANDBY → PAUSE → TOC read → PLAY/SEEK/SCAN`, ouverture/fermeture plateau, « After TOC is read, the <PAUSE> status is at the 0 frame, 2 […]» ; §8.2 p. 77-79 `CDC_CdInit` (fermeture plateau si OPEN/NODISC, réglage de standby) et `CDC_CdOpen` (ouvre plateau, arrête drive) ; §3.3 p. 31 durées d'initialisation.
- **IMPACT** : faible à moyen ; jeux/utilitaires qui ouvrent le plateau ou attendent les états OPEN/NODISC/TOC ; la plupart des jeux appellent Initialize une fois au boot et attendent PAUSE/TOC ; le code saute le spin-up (déjà simulé au reset) mais pas les transitions documentées.
- **CORRECTION** : ajouter un état plateau/disque (`closed/open`, disque présent/absent), transitions OPEN/NODISC/BUSY/TOC/PAUSE/2 s, commande tray open/close (CDC_CdOpen/CdInit bits), spin-up et TOC (lecture réelle ou simulée) ; effort M/L, dépendance CD-02a/CD-04a ; test : séquence complète init→TOC→PAUSE 2s, ouverture/fermeture.
- **RISQUE** : moyen ; toucher aux transitions peut casser les jeux qui attendent PAUSE immédiat ; préserver le comportement actuel en option ou vérifier traces.

#### CD-05b — Set Sector Length `$60` ignoré : toujours 2048 octets, Calculate Actual Size `$52` toujours ×1024 mots
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_cd.c:918` :
  ```c
  918    case 0x60: cd->hirq |= HIRQ_ESEL; respond_status(s); break;   // Set Sector Length: only 2048-byte user data is modelled
  ```
  Le cas n'enregistre aucune taille ; `disc_byte`/`saturn_cd_data_byte` utilisent `SECTOR_USER 2048` (`l.31,139,1324-1345`) ; `case 0x52` (`l.932-937`) calcule `count * (SECTOR_USER/2) = *1024` mots.
- **PREUVE DOC** : `ST-162` §8.2 p. 95 `CDC_SetSctLen` : « Sets the length of one sector in the next cases. • Gets sec […]»
- **IMPACT** : faible à moyen ; jeux utilisant des transferts de secteurs bruts 2336/2352 (streaming vidéo/XA, certains jeux de données) reçoivent seulement 2048 octets ; Calculate Actual Size faux pour ces tailles.
- **CORRECTION** : stocker `getslen`/`putslen` (2048/2336/2340/2352) dans `SaturnCd`, adapter `saturn_cd_data_byte` (décalage/ longueur selon format secteur), `xfer_pos`/`words` et `case 0x52` ; effort M, dépendance format secteur/image; test : 2336/2352 sur secteur Mode1/Mode2, taille calculée = mots correspondants.
- **RISQUE** : faible à moyen ; changer le défaut (2048) ne doit pas affecter les jeux standards ; vérifier les tests CD existants.

#### CD-06a — Play Disc : modes de répétition (`CDC_PM_REP_*`, répétition max/infinie, pas de déplacement) absents
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_cd.c:510-540` (`play`) et `l.845-903` (`case 0x11` Pause/Seek/Stop) : `play` ne lit que bit23 (FAD/track), bit7? (no change) et `cr3 & 0x8000` (play mode no pickup move) ; aucun compteur de répétition, aucune relance à `play_end`, `play_end` est seulement la fin du flux.
- **PREUVE DOC** : `ST-162` §8.2 p. 82-83 `CDC_CdPlay` (CdcPly) et §6.5 p. 67 : `Play Mode` bits 6-0 maximum repeat count 0x00 no repeat, 0x01~0x0E repeat 1-14, 0x0F infinite repetitions, 0x7F no change ; bit7 « 1: Does not move pickup to start position » ; §4.2 p. 37 : « CD Play Repeat Process — After the frame of the play end po […]»
- **IMPACT** : faible à moyen ; jeux/lecteurs CD-DA en boucle, boucles de séquences audio/FMV avec répétition ; jeux standards sans repeat non concernés.
- **CORRECTION** : décoder `pmode` (bits 6-0 repeat max, bit7 no move) dans `case 0x10`/`play`, maintenir compteur de répétition, revenir à `play_start` à `play_end+1` selon mode, gérer repeat count exponentiel jusqu'à 14 ; effort M, dépendance `stream_begin`/`play_end` ; test : plage de 3 secteurs repeat 2, puis arrêt au-delà du max.
- **RISQUE** : faible à moyen ; les boucles audio existantes peuvent changer de comportement.

#### CD-06b — Seek `$11` : pas de délai/statut SEEK/BUSY, position sautée directement en PAUSE + PEND
- **VERDICT : CONFIRMÉ** (défaut supplémentaire/renforcé par rapport à l'audit qui qualifie le seek de « correct »)
- **PREUVE CODE** : `saturn_cd.c:845-903` `case 0x11` : pour cible ≠0xFFFFFF et disque présent, `cd->fad = target ...` (`l.898-899`) puis `cd->status = PAUSE` (`l.889`) ; `if (target != 0xffffffu) cd->hirq |= HIRQ_PEND` (`l.901`) ; aucun `seek_cycles`/`seek_time` n'est armé pour cette commande (contrairement à `stream_begin`/`startup_cycles`), pas de statut `ST_SEEK` (`0x04`) ni `ST_BUSY` transitoire.
- **PREUVE DOC** : `ST-162` §8.2 p. 83 « Seek play position CDC_CdSeek [SR] » : « Moves (seeks) the play position (pickup) according to the d […]» ; §4.1 p. 33-35 (commandes de drive : Seek, états `BUSY` puis `SEEK` puis `PAUSE`/`PLAY`, transitions figure 4.1) ; §4.2 p. 37 : « By changing play end, seek, and the play range, <PAUSE> occ […]» (PEND concerne la fin de plage, pas le seek lui-même).
- **IMPACT** : moyen ; un jeu qui suit le statut après Seek (attend SEEK puis PAUSE/PLAY) voit un PAUSE immédiat et PEND immédiat ; le timing des commandes suivantes/lectures dépend du seek ; les jeux qui ne font qu'un seek puis Play peuvent fonctionner par chance.
- **CORRECTION** : sur Seek vers une cible, armer `seek_cycles = seek_time(from, target)` (modèle matériel ou référence), statut `ST_BUSY` puis `ST_SEEK` (`cd_advance_events` gère `seek_cycles` et `pace_acc`), à l'arrivée statut `PAUSE`/`PLAY` et PEND si hors plage ; effort M, dépendance `seek_time`/`stream_begin` ; test : Seek long 500 ms, vérifier statut BUSY/SEEK/PAUSE et durée.
- **RISQUE** : moyen ; les films TAS/CD existants peuvent dépendre du seek instantané actuel ; vérifier `saturn_cd`/`saturn_cd_speed`.

#### CD-06c — Scan `$12` : statut PAUSE + PEND immédiats, aucun balayage réel, pas de son -12 dB
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_cd.c:904-906` :
  ```c
  904    case 0x12:                                                              // Scan
  905        cd->end_detect_cycles = 0; cd->end_pause_cycles = 0; cd->end_efls = 0;
  906        cd->status = ST_PAUSE; cd->hirq |= HIRQ_PEND; respond_status(s); break;
  ```
- **PREUVE DOC** : `ST-162` §8.2 p. 83-84 `CDC_CdScan` : « Scans the CD. Scanning continues until a CD drive command ( […]» ; §4.1 p. 33 (drive command status).
- **IMPACT** : faible ; peu de jeux utilisent Scan (lecteurs CD, fonctions de navigation audio) ; aucun jeu d'action standard.
- **CORRECTION** : implémenter un état `ST_SCAN` avec direction, avance rapide des FAD (audio audible -12 dB ou muet selon zone), arrêt sur nouvelle commande/limite de plage, PEND en fin ; effort M/L, dépendance lecteur/audio ; test : Scan FWD sur CD-DA puis Play/Stop, vérifier statut/position.
- **RISQUE** : faible.

#### CD-07a — Get Copy Error `$67` renvoie toujours 0 : sans objet tant que copie absente
- **VERDICT : SANS OBJET** (si les commandes de copie restent absentes ; à revoir avec CD-02b)
- **PREUVE CODE** : `saturn_cd.c:944-946` `case 0x67` : remet CR1..CR4 à 0 (dont CR2=0) ; `CDC_COPY_OK` = 0 est la valeur initiale.
- **PREUVE DOC** : `ST-162` §8.2 p. 98 `CDC_GetCopyErr` : `cpyerr : copy/move error information` ; constantes `CDC_COPY_OK Normal end ...... initial value`, `CDC_COPY_NG Error is caused`, `CDC_COPY_BUSY Copy/Move process is in progress`. Sans copie, aucun code d'erreur ne peut survenir.
- **IMPACT** : nul aujourd'hui ; deviendra un défaut si CD-02b est implémenté sans mettre à jour 67.
- **CORRECTION** : aucune pour l'instant ; avec CD-02b, renvoyer l'erreur réelle (OK/NG/BUSY) ; effort S ; test après implémentation copie.
- **RISQUE** : nul.

#### CD-07b — Get Sector Info `$54` : l'audit affirme qu'il ne renvoie pas les champs séparés ; c'est faux, il correspond à `CdcSct`
- **VERDICT : RÉFUTÉ**
- **PREUVE CODE** : `saturn_cd.c:907-915` :
  ```c
  907    case 0x54: {                                                            // Get Sector Info: frame address of a buffered sector, XA subheader
  908        const unsigned i = cr2 & 0xff;
  909        if (i >= sectors) { ... rejected ... }
  910        const uint32_t fad = cd->buf_fad[partition_base(cd, part) + i];
  911        reg_set(s, REG_CR1, (uint16_t)(cd->status << 8 | cd->options << 4 | (fad >> 16 & 0xff)));
  912        reg_set(s, REG_CR2, (uint16_t)fad);
  913        const uint8_t *h = sector_header(s, fad);
  914        reg_set(s, REG_CR3, h[0] << 8 | h[1]);
  915        reg_set(s, REG_CR4, h[2] << 8 | h[3]);
  ```
  CR1/CR2 donnent FAD (octets haut/bas), CR3 = `FN<<8 | CN`, CR4 = `SM<<8 | CI`, exactement les cinq champs de `CdcSct` (FAD, FN, CN, SM, CI). `sector_header` (`l.237-246`) lit les 4 octets du sous-en-tête XA d'un secteur Mode2 (et renvoie 0 pour les autres).
- **PREUVE DOC** : `ST-162` §7.2.6 p. 71 : `CdcSct` : `CDC_SCT_FAD (Sint32) Frame address`, `CDC_SCT_FN (Uint8) File Number`, `CDC_SCT_CN (Uint8) Channel Number`, `CDC_SCT_SM (Uint8) Sub mode`, `CDC_SCT_CI (Uint8) Coding information` ; §8.2 p. 93 `CDC_GetSctInfo` : « Gets header information (FAD) and subheader information of […]» ; §5.4 p. 48 format sous-en-tête `FN CN SM CI` répété.
- **IMPACT** : nul (le format renvoyé est correct) ; si le secteur n'est pas Mode2 XA, les champs sous-en-tête valent 0, ce qui est conforme au fait qu'il n'y a pas de sous-en-tête.
- **CORRECTION** : aucune ; corriger l'audit. Test : secteur Mode2 avec sous-en-tête `0x11 0x22 0x33 0x44`, vérifier CR3=0x1122, CR4=0x3344 et FAD ; secteur Mode1 vérifier 0.
- **RISQUE** : aucun.

#### CD-08a — Lecture des filtres/connecteurs (`Get Filter Range/Subheader/Mode/Connection`, `CdGetCon`, `GetLastBuf`) absente
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `command` (`saturn_cd.c:711-1019`) ne traite que `0x30, 0x40, 0x42, 0x44, 0x46, 0x48` (écriture/réglage) ; aucun cas `0x41/43/45/47` ni commande GetLastBuf/GetCon ; le `default` (`l.1014-1019`) incrémente `unhandled`.
- **PREUVE DOC** : `ST-162` §8.2 p. 86-90 : `CDC_CdGetCon` (« Gets the connection destination of the CD device »), `CDC_CdGetLastBuf` (« Gets the buffer partition number of the storage destination […]»), `CDC_GetFiltRange` p. 87 (« Gets the frame address range for the filter »), `CDC_GetFiltSubh` p. 88 (« Gets subheader conditions for the filter »), `CDC_GetFiltMode` p. 89 (« Gets the filter mode »), `CDC_GetFiltCon` p. 90 (« Gets the filter connection destination »).
- **IMPACT** : faible ; principalement diagnostic/outils et quelques jeux qui relisent leur configuration de filtre ; la lecture des fichiers ne dépend pas de ces getters.
- **CORRECTION** : ajouter les commandes de lecture des filtres (miroir des setters) et GetLastBuf/GetCon, avec réponses DRDY/CR ; effort M, dépendance modèle filtres ; test : régler filtre puis relire chaque champ, GetLastBuf après stockage d'un secteur.
- **RISQUE** : faible.

#### CD-08b — Chaînage des filtres limité à 24 sauts (protection boucle infinie)
- **VERDICT : SANS OBJET** (choix d'implémentation/sécurité ; la doc ne décrit pas le comportement d'une boucle de filtres)
- **PREUVE CODE** : `saturn_cd.c:246-263` :
  ```c
  250    unsigned n = cd->device_filter;
  251    for (unsigned hop = 0; hop < SATURN_CD_SELECTORS && n < SATURN_CD_SELECTORS; ++hop) {
  ...
  259        if (!match) { n = f->no; continue; }
  ```
  Boucle bornée à 24, aucune détection de cycle au-delà.
- **PREUVE DOC** : `ST-162` §5.3 p. 43-48 décrit 24 sélecteurs indépendants, chaînage true/false (`no` vers autre filtre), sans spécifier de comportement en cas de cycle infini ; §8.2 p. 90 `CDC_ResetSelector` / setter `SetFiltCon`.
- **IMPACT** : nul pour les configurations saines (une chaîne de 24 filtres au plus) ; un cycle de filtres est une erreur de programme non documentée.
- **CORRECTION** : aucune ; éventuellement journaliser si 24 sauts atteints sans routage ; test d'une chaîne de 24 filtres.
- **RISQUE** : aucun.

#### CD-09a — ISO9660 : pas de multi-session (volume descriptor de la première session seulement)
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_cd.c:563-613` (`cd_root`, `cd_dir`, `iso_entries`) : `cd_root` lit le Primary Volume Descriptor à `16 * SECTOR_USER + 156` sur le flux `disc_byte` de la piste 1 (`l.563-569`), sans parcourir les sessions ni le dernier volume descriptor ; `disc_byte` mappe le premier secteur de données de la piste 1.
- **PREUVE DOC** : `ST-162` §6.1 p. 50-52 : « The CD block file system supports a logic format that conforms to ISO9660 » ; p. 51-52 : « In multi session cases, the file system refers to the volum […]» ; §8.2 p. 91-95 fonctions `ChgDir/ReadDir/GetFileScope/TgetFileInfo/ReadFile/AbortFile`.
- **IMPACT** : faible (multi-session rare sur Saturn ; quelques disques avec piste audio/mises à jour ou CD extra) ; la majorité des jeux mono-session sont corrects.
- **CORRECTION** : détecter les sessions dans la TOC (lead-in/lead-out, sessions multi), lire le volume descriptor de la dernière session, ajuster LBA/session ; effort M/L, dépendance TOC/lecture disque ; test : image multi-session avec deux PVD, vérifier répertoire racine de la dernière.
- **RISQUE** : faible.

#### CD-09b — « Sous-répertoires imbriqués non lus au-delà de la table courante » : faux, le changement de répertoire est récursif
- **VERDICT : RÉFUTÉ**
- **PREUVE CODE** : `saturn_cd.c:615-708` (`file_system`) :
  ```c
  626    unsigned id = (uint32_t)(cr3 & 0xff) << 16 | cr4;
  ...
  665        uint32_t lba, size;
  666        cd_dir(s, &lba, &size);
  667        if (op == 0x70 && id == 0) { ... }
  670        } else if (op == 0x70) {
  671            iso_entries(s, (unsigned)id, &e, &found);
  672            if (found && (e.flags & 2)) { lba = e.lba; size = e.size; }
  673        }
  ...
  691        cd->dir_lba = lba; cd->dir_size = size;
  ```
  `case 0x70` change `dir_lba`/`dir_size` vers l'entrée `id` si c'est un répertoire (flag 2), et `iso_entries` relit ensuite les enregistrements ISO9660 à partir du nouveau `dir_lba`/`dir_size` : n'importe quelle profondeur de sous-répertoires peut être atteinte par appels successifs à `Change Directory` (id root/current, puis id dans le répertoire courant). Aucune table figée « au-delà de la table courante ».
- **PREUVE DOC** : `ST-162` §6.1 p. 50-52 (gestion ISO9660, arborescence de répertoires) ; §8.2 p. 91 `CDC_ChgDir` : « Moves the current directory to the directory shown by the d […]».
- **IMPACT** : nul (le code gère les sous-répertoires par changement de dir courant) ; la limite des 254 fichiers par répertoire n'est pas appliquée (le code scanne tout le répertoire à chaque appel), ce qui est plus permissif.
- **CORRECTION** : aucune pour la récursivité ; éventuellement limiter/structurer la table à 254 fichiers selon doc si un jeu en dépend ; test : root → sous-dir1 → sous-dir2 → fichier, ReadFile.
- **RISQUE** : aucun.

#### CD-09c — Buffer plein : le code reste en `PLAY` et pose BFUL sans passer en `<PAUSE>` comme la doc
- **VERDICT : CONFIRMÉ** (défaut supplémentaire non relevé par l'audit)
- **PREUVE CODE** : `saturn_cd.c:390-441` (`stream_fill`) :
  ```c
  405        if (cd->buf_count >= SATURN_CD_BUFFER) break;
  ...
  420    if (cd->buf_count == SATURN_CD_BUFFER) cd->hirq |= HIRQ_BFUL;
  421    if (cd->pend_count) { cd->status = ST_PLAY; return; }
  ```
  Lorsque le buffer est plein et qu'il reste des secteurs à livrer, le statut est forcé à `ST_PLAY` (au lieu de `<PAUSE>`), `BFUL` est posé ; la reprise se fait par les ticks de rythme (`l.1040-1055`) quand de la place se libère, mais le statut affiché reste PLAY.
- **PREUVE DOC** : `ST-162` §4.2 p. 38 : « If the CD buffer becomes full, a <PAUSE> will occur and the […]» ; §3.1 p. 28 BFUL bit3.
- **IMPACT** : faible à moyen ; un jeu qui attend `<PAUSE>` avant de consommer le buffer ou qui gère le flux sur BFUL/statut peut mal réagir ; la plupart des jeux lisent le buffer et continuent, mais le statut est faux.
- **CORRECTION** : dans `stream_fill`, si buffer plein et `pend_count>0`, poser `status = ST_PAUSE` (et rester en pause tant que plein), puis à la libération de place repasser `PLAY` et reprendre la livraison ; effort S/M, dépendance gestion buffer/Get Sector Data/Delete ; test : remplir 200 blocs avec flux continu, vérifier BFUL + PAUSE, supprimer des secteurs → reprise PLAY et livraison.
- **RISQUE** : faible à moyen ; changer le statut peut affecter le timing des rapports périodiques et les jeux/films CD.

#### CD-10a — Authentification `$E0`/`$E1` : vérifie seulement le préfixe « SEGA SEGASATURN » ; pas de code de sécurité/licence
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_cd.c:188-194` (`disc_auth_type`) :
  ```c
  188    static uint8_t disc_auth_type(const Saturn *s)
  189    {
  190        static const char id[] = "SEGA SEGASATURN ";
  191        if (!s->disc) return 0;
  192        for (unsigned i = 0; i < sizeof id - 1; ++i)
  193            if (disc_byte(s, i) != id[i]) return 2;
  194        return 4;
  ```
  `case 0xe0` (`l.976-1001`) ne fait que planifier un seek vers FAD 150 et calculer `auth_type` (4 si préfixe présent, sinon 2), pose EFLS ; aucun contrôle du contenu du code de sécurité ni de la licence.
- **PREUVE DOC** : `ST-040-R4-051795.txt` §4.4 p. ?? (texte : « The security code is placed immediately after the SYSTEM ID […]» ; voir aussi §4.4 p. 28-30) ; `ST-079B-R3-011895.txt` p. 2-3 : « Before the game begins, the boot ROM checks for a SEGA SATURN game disc and… » ; `ST-162` §4 p. 33-39 statuts du disque (le bloc CD lui-même ne valide pas le code ; c'est le boot ROM/System Program).
- **IMPACT** : faible en jeu légitime (les images de jeux officielles passent) ; **plus permissif** que le matériel pour copies non licenciées (pas de rejet) ; jeux qui dépendent d'un échec d'authentification pourraient se comporter différemment ; impact réel surtout pour HLE (pas de vérification cryptographique).
- **CORRECTION** : implémenter la lecture/validation du code de sécurité (ou au minimum lire la zone et exposer le statut/longueur corrects) et les réponses E0/E1 complètes ; effort L, dépendance ST-040 (format cryptographique non fourni entièrement) et boot ROM ; test : image avec code sécurité valide/invalide, statut E0/E1.
- **RISQUE** : faible pour les jeux légitimes ; un contrôle strict pourrait rejeter des homebrews/tests ; garder profil permissif configurable.

#### CD-11a — CD-XA : sous-code et ADPCM XA non décodés ; Form2 traité comme 2048 octets
- **VERDICT : CONFIRMÉ**
- **PREUVE CODE** : `saturn_cd.c:125-144` (`disc_byte`) :
  ```c
  139        const uint64_t at = sector * 2352u + 24u + offset % SECTOR_USER;
  ```
  le code saute 24 octets (synchro+en-tête+sous-en-tête dupliqué) et lit toujours `SECTOR_USER`=2048 octets (Form1) ; pour un secteur Form2 (2324 octets utiles) il tronque à 2048 ; `stream_fill` ne décode aucun ADPCM XA, ne lit pas le sous-en-tête pour router l'audio XA, et le mixeur SCSP ne reçoit que CD-DA via `saturn_cdda_sector` (`l.378-384`).
- **PREUVE DOC** : `ST-162` §5.4 p. 48 : figure 5.8 « CD-ROM XA Mode 2 Form 1 (2048 user data) ; Mode 2 Form 2 (2324 user data) » et §5.4.2 : sous-en-tête FN/CN/SM/CI ; §5.4.2 p. 48 « (a) Sub header except for Mode 2 (mode part within header i […]» ; §1 p. 4-5 : « CD-ROM XA standard and multi-session… CD-ROM XA area » ; §4.2 p. 37-39 (secteurs XA, sous-code).
- **IMPACT** : faible à moyen ; jeux avec FMV audio XA (certains jeux Saturn utilisent XA ADPCM pour voix/musique) : audio muet/faux ou données Form2 tronquées ; jeux CD-DA et jeux Mode1/Form1 standards non concernés.
- **CORRECTION** : lire le mode/Form du secteur (octet 15 ou sous-en-tête), gérer 2048/2324/2336/2352, router les secteurs XA audio vers un décodeur ADPCM (4 bits/8 bits, fréquences/stéréo selon coding info) et le mixer ; effort L, dépendance ST-162 §5.4 et SCSP/audio ; test : secteur Form2 2324 octets, flux XA ADPCM décodé, sous-en-tête associé.
- **RISQUE** : moyen ; modifier `disc_byte` peut changer l'alignement des jeux existants si des images XA sont mal classées ; tester `saturn_cd`, `saturn_files`.

#### CD-11b — Sous-code Q/RW : déjà couvert par CD-04b (doublon de §7.2)
- **VERDICT : CONFIRMÉ** (doublon de CD-04b ; non recompté séparément dans le décompte final)
- **PREUVE CODE / DOC** : voir CD-04b (`saturn_cd.c:1068-1081`, `ST-162` §4.3 p. 39-40, §8.2.3 p. 85).
- **IMPACT / CORRECTION / RISQUE** : voir CD-04b.

#### CD-12a — Commandes et fonctions absentes listées au §7.2 : FAD search, copy/move/write, filtres (doublons), MPEG (doublon), et REJECT réel des commandes inconnues
- **VERDICT : CONFIRMÉ** (l'audit a raison sur l'absence, mais le comportement « répond statut en REJECT » est faux)
- **PREUVE CODE** :
  - FAD search (`CDC_ExeFadSearch`/`GetFadSearch`) : aucun cas dans `command` (`saturn_cd.c:711-1019`), default `unhandled`.
  - Copy/Move/Write : absents (voir CD-02b).
  - `default` (`l.1014-1019`) :
    ```c
    1014    default:
    1015        cd->unhandled++;
    1016        cd->last_unhandled = cr1 >> 8;
    1017        respond_status(s);
    1018        break;
    ```
    `respond_status` (`l.157-180`) écrit le statut courant du drive (PAUSE/…) sans forcer `0xFF`/REJECT.
- **PREUVE DOC** : `ST-162` §8.2 p. 96-97 `CDC_ExeFadSearch` (« Starting at designated sector position… with frame address […]») et `CDC_GetFadSearch` p. 97 ; §8.2 p. 95-98 `CDC_PutSctData`/`CopySctData`/`MoveSctData` ; §7.2.4 p. 59 : tableau des statuts : « Status FFH indicates REJECT (abnormal command) » ; §3.3 p. 29 : `REJECT (improper command) : Command itself is invalid due to mistake in command format.`
- **IMPACT** : moyen pour REJECT (un jeu qui envoie une commande non supportée ou mal formée reçoit un statut normal au lieu de `0xFF`, peut croire le succès et continuer sur des données invalides) ; faible pour FAD search/copy (fonctions rares).
- **CORRECTION** : dans `default`, forcer CR1 high=0xFF (REJECT) et CR2..4=0/0xFF selon doc ; implémenter FAD search, copie/déplacement/écriture secteurs ; effort S pour REJECT, M/L pour les commandes ; test : commande inconnue → statut FFH ; FAD search sur partition, copy/move.
- **RISQUE** : faible à moyen ; le rejet correct peut changer le comportement de jeux qui envoyaient des commandes non gérées et profitaient du faux succès (rare, mais à vérifier sur traces).

#### CD-13a — Test : l'audit dit « aucun test » pour les commandes absentes ; en réalité `saturn_cd` couvre les commandes gérées mais pas elles
- **VERDICT : CONFIRMÉ** (pas de test des commandes absentes ; tests existants couvrent les commandes présentes : `test_saturn_cd.c`, `saturn_cd_speed_test`, `saturn_pad`).
- **PREUVE CODE** : `memscan/tests/test_saturn_cd.c` (TOC, Play FAD, Get Sector Data, Get Sector Info, TXFER, etc. lignes 70-130) ; aucun test d'éjection, sous-code, E0/E1 (hors HLE), copie, filtres getters.
- **PREUVE DOC** : `ST-162` §8.2 p. 76-103 liste toutes les fonctions ; la présence de tests n'est pas un point Sega, mais l'audit affirme « Test : aucun » pour les commandes absentes, ce qui est exact ; les tests existants ne couvrent que le sous-ensemble présent.
- **IMPACT** : nul pour le comportement actuel ; risque de régression lors des corrections futures (à couvrir par de nouveaux tests).
- **CORRECTION** : ajouter des tests ciblés pour chaque correction (REJECT, DCHG, SETSECTLEN, seek/scan, repeat, BFUL/PAUSE, sous-code, E0/E1, copie/filtres) ; effort M.
- **RISQUE** : aucun.

---

## Conclusion — décompte des verdicts et principaux résultats

### Décompte

133 entrées numérotées ont été examinées (les 5 notes sans identifiant de défaut ne sont pas comptées). Trois entrées sont des doublons explicites conservés pour la traçabilité (SCU-09a = SCU-05c, SCU-09b = SCU-02b/02c/05a/05b, CD-11b = CD-04b) : hors ces 3 doublons, on compte **130 défauts distincts** (CONFIRMÉ 91, RÉFUTÉ 16, SANS OBJET 13, INCERTAIN 10).

| Verdict | Nombre |
|---|---:|
| **CONFIRMÉ** | **94** |
| **RÉFUTÉ** | **16** |
| **SANS OBJET** | **13** |
| **INCERTAIN** | **10** |
| **Total** | **133** |

Détail des 16 réfutations (avec renvoi) : `SH2-01a` saturation MAC.L négative (en réalité correcte) ; `SH2-07g` TEMP FRT non décomposé (en réalité implémenté) ; `SH2-08c` OVF WDT non effacé (en réalité effacé par écriture 0) ; `MEM-03a` MINIT/SINIT « non vérifiable » (en réalité spécifié par `Sattechs.txt`, code conforme) ; `MEM-06c` contention entre les deux SH-2 « non modélisée » (en réalité `bus_until` partagé) ; `SCU-03a` Sound Request jamais levé (faux : source 6 levée par `saturn_snd_tick`) ; `SCU-03b` System Manager jamais levé (faux : source 7 levée par `smpc_service`) ; `SCU-06b` destinations D1 0x8/0x9 « ignorées » (faux : non définies par la doc) ; `SCU-06c` conditions V/END et MVI dest 0x8/0xB (faux : non définies par la doc) ; `SMPC-01a` MSHON sans effet (pas un écart : maître déjà allumé) ; `SMPC-03c` bouton reset prétendument exposé en `saturn_hle_sys.c:540` (cette ligne efface un NMI) ; `SMPC-05a` SETTIME/SETSMEM (conformes hors durée) ; `CD-02c` DRDY sur Read File (inexact : pas de transfert hôte dans Read File) ; `CD-04a` variantes de statut « courant/périodique/défaillant » (GetLastStat est logiciel, GetCurStat=0x00, GetPeriStat=périodique) ; `CD-07b` Get Sector Info « ne renvoie pas les champs séparés » (faux : CR1/2=FAD, CR3=FN/CN, CR4=SM/CI = `CdcSct`) ; `CD-09b` sous-répertoires imbriqués non lus (faux : `Change Directory` met à jour `dir_lba`/`dir_size`).

### Erreurs ou omissions les plus lourdes relevées dans l'audit

1. **DMA indirect du SCU (SCU-01c)** : l'audit écrit et valide l'ordre `{octets, destination, source|fin<<31}`, alors que le manuel ST-097 §2.1 p. 20-24 spécifie `{source, destination, octets|fin<<31}` (l'exemple figure 2.8 est sans ambiguïté). Le code et le test `test_saturn_scu_dma.c` implémentent l'ordre inverse : tout jeu utilisant une table indirecte conforme échoue ou transfère vers une mauvaise adresse. Aucun test ne compare à la doc sur ce point.
2. **MINIT/SINIT (MEM-03a)** : l'audit les déclare « non vérifiables » alors que `Sattechs.txt` (Using Dual CPUs on the SEGA SATURN, §2.2 p. 1 et §5 p. 6) impose explicitement la direction (MINIT=esclave, SINIT=maître) ; le code est conforme.
3. **FRT (SH2-07d/e/f)** : l'audit valide ICR/capture et les drapeaux ; en réalité ICR n'est jamais alimenté par `ici_apply`, les drapeaux FTCSR sont écrivables à 1/effaçables sans lecture, et une lecture OCR après bascule OCRS renvoie le mauvais registre.
4. **WDT (SH2-08d/e)** : valeurs de reset absentes (WTCSR=0 au lieu de 0x18, RSTCSR=0 au lieu de 0x1F), bits réservés 4-3 effacés au lieu de rester à 1, OVF posé à tort en mode watchdog.
5. **DIVU (SH2-05c)** : `INT_MIN / -1` et quotient `+2^31` ne déclenchent ni OVF ni saturation (`0x80000000` renvoyé au lieu de `0x7FFFFFFF` avec OVF) ; l'audit ne le voit pas.
6. **SCU (SCU-01b/01c, SCU-04a/b, SCU-07c/d/e, SCU-08a/b/c)** : en plus du DMA indirect, RUP/WUP ne réécrivent jamais DxR/DxW ; Timer 0 est décalé par rapport à VBlank OUT (et compte des lignes hors zone active) ; Timer 1 ignore T1S et le 7 MHz ; le DMA DSP bugue sur `count=0` et sur `add_mode` en lecture ; les verrous PPAF/PDA ne sont pas respectés. L'audit notait « Timer 0 comparable » et « DMA DSP conforme au modèle Saturnus », ce qui est trop indulgent.
7. **SMPC (SMPC-01b, 02a, 03a/b/d, 06a/b/c, 07a)** : l'audit minimise CDON/CDOFF/SYSRES/NMIREQ et invente un bouton reset HLE ; les délais sont 2,5 à 6 fois trop courts ; INTBACK écrit un 17e octet non documenté ; les formats souris/clavier/multitap/analogique/MD sont absents.
8. **Bloc CD (CD-02a/b, 04b, 05a/b, 06a/b/c, 09a/c, 10a, 11a, 12a)** : le statut sur buffer plein reste `PLAY` au lieu de `<PAUSE>` ; Seek et Scan n'ont ni durée ni état SEEK/SCAN ; Set Sector Length et Play repeat sont ignorés ; les commandes inconnues ne renvoient pas `REJECT` (`FFH`), contrairement à ce qu'affirme l'audit ; l'authentification ne vérifie que le préfixe du SYSTEM ID ; XA Form2/ADPCM et sous-code sont absents.
9. **Points où l'audit est conforme au code mais où le code s'écarte de la doc sans que l'audit le signale** : reset VBR=0x06000000 au lieu de 0 (SH2-04h), masque SR forcé à F sur erreur d'adresse (SH2-01c), PC sauvegardé de l'erreur d'adresse (SH2-01b), ICR non capturé (SH2-07d), CKCHG reset LSI incomplet (SMPC-04b).

### Risques transverses pour les corrections

- **Synchronisation et films TAS** : les coûts de bus SH-2/SCU/DSP, les délais SMPC/Saturnus (92 horloges, 3 VBlank), le modèle de seek Saturnus et le latch SCU sont des mesures/choix explicites (§13.1). Toute correction « doc » de ces points doit être placée derrière un profil de compatibilité ou une option pour ne pas casser les références de désynchronisation et les films.
- **État sauvegardé** : ajouter des champs à `SaturnState` (état CD tray/on-off, filtres complets, ICR/OCR, compteurs timers, etc.) impose de maintenir `SaturnStateDump` (`saturn.h`, `saturn_state_dump`, layout v1/v2/v3) et les tests de parité de carte.
- **Tests à écrire** : les défauts confirmés ne sont presque jamais couverts par les tests actuels (les tests existants vérifient souvent le code contre lui-même, ex. `test_saturn_scu_dma` pour l'ordre indirect, `test_saturn_cache` pour le timing DIVU). Prioriser : table DMA indirecte figure 2.8, MINIT/SINIT+ICR, flags FRT/OCR, WDT reset/OVF, DIVU `INT_MIN/-1`, Timer 0/1 relatif à VBlank OUT, count=0/add_mode DSP, INTBACK formats/OREG16, statut CD BFUL/PAUSE, REJECT des commandes inconnues, `CdcSct`.

### Limites de cette contre-vérification

- Aucun code n'a été modifié, aucun jeu/BIOS ni fenêtre n'a été lancé : les verdicts reposent sur la lecture contradictoire du code et des manuels fournis (`sega-docs-txt`), plus les tests unitaires existants lus.
- Pour les points marqués `INCERTAIN`, la doc ne tranche pas (intermédiaire DIVU, valeurs des zones ouvertes, NetLink non documenté dans le dossier, mode direct/Virtua Gun hors manuel fourni, polarité CDRES) ou le code est trop éloigné d'un oracle matériel pour conclure sans mesure ; conformément à la consigne, aucune de ces entrées n'a été déclarée conforme ou réfutée sans preuve.
- `ST-040-R4` (format du disque et code de sécurité) est bien présent dans `sega-docs-txt` et a été utilisé pour CD-10a, contrairement à ce qu'indique §14.2 de l'audit qui le classe « non lu ».



