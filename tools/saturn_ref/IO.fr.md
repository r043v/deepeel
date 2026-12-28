# Comparer les entrées et les livraisons CD avec desync

Appliquer `io_probes.patch` avec `patch -p1` dans un dossier de travail
contenant des copies de `saturn_devices.c`, `saturn_cd.c` et du `smpc.cpp`
Saturnus instrumenté de waterbox. Recompiler ces unités dans les deux
exécutables de diagnostic. Activer `REF_SECDELIV=1` côté Saturnus.
Enregistrer stderr séparément pour chaque machine.

- `poll` indique la demande de périphériques (bit 3 de IREG1 au premier
  échantillonnage natif, passage à InputLagged=false côté Saturnus).
  Le port peut rééchantillonner plus tard. Ce marqueur ne date pas ce second accès.
- `report` contient les quatre premiers octets publiés dans OREG, dans
  l’ordre de lecture. Ce contrôle vise la première manette numérique,
  rapport simple sans multitap.
- `secdeliv` indique la FAD de chaque secteur de données envoyé au filtre
  avant incrément, hors audio, recherche et attente du tampon.

Le décalage signé s’ajoute à chaque numéro de trame avant filtrage inclusif.
Un tick vaut une trame. Le convertisseur refuse une classe absente ou
plus de huit événements de même classe par trame.

```bash
python3 tools/saturn_ref/io_events.py port.log p 1 1250 1956
python3 tools/saturn_ref/io_events.py ref.log r -600 1250 1956
for a in p r; do build/deepeel desync ingest "$a.drp" "$a.dsy"; done
build/deepeel desync p.dsy r.dsy --domain secdeliv
build/deepeel desync evdiff p.ev r.ev --kinds report --align
```

Le premier contrôle conserve les trames vides. Le second compare par rang
après alignement. Une lecture manquante décale les rangs suivants.

Pour des recherches par adresse avec lecteur cadencé, ajouter
`REF_SEEKLOG=1` côté Saturnus et `--seek` aux deux conversions. Utiliser
une plage contenant les cinq classes. `seekcmd` compare le début de la
recherche native à StartSeek (bit d’adresse retiré). `seekplay` date
l’expiration du délai natif avant remplissage et l’entrée en lecture de
Saturnus. Le délai jusqu’à `secdeliv` peut donc différer. Éviter les
commandes par piste et index dont la cible brute ne donne pas la FAD.
Une recherche annulée peut ne produire aucune sortie.

Pour localiser les transitions indépendamment de l’alignement,
`deepeel desync screens a.scr b.scr --changes --pct 25` signale aussi
les paires consécutives dont au moins 25 % des cellules changent au-delà
de la tolérance. Ce seuil sert également à l’appariement. Une animation
peut le franchir et un fondu progressif rester en dessous.

### Changements de mots longs en WRAM

Pour une plage de mots alignés surveillée sur les deux moteurs, convertir
les lignes `ww f=12 A=06000100 w4 v=12345678 pc=06002000` de REF_WATCHW
et de la sonde native. Dater chaque ligne de la trame contenant l’écriture.
Un point de surveillance natif doit observer chaque changement du mot.
Conserver les lignes antérieures pour initialiser la dernière valeur connue.
Sans historique, la première observation compte comme changement.

```bash
python3 tools/saturn_ref/write_events.py port.log 0 10 50 >p.ev
python3 tools/saturn_ref/write_events.py ref.log -2 10 50 >r.ev
build/deepeel desync evdiff p.ev r.ev --no-pc
```

Ajouter `--schedule` aux deux conversions pour neutraliser les valeurs
après filtrage des réécritures identiques. Un tick vaut une trame.
Le flux unique x=0 regroupe tous les producteurs. Le PC natif peut être
celui du bloc. Vérifier le producteur dans la sonde avant toute attribution.
Une écriture partielle dans la fenêtre invalide la conversion.

### Retrouver la dernière écriture avant une lecture

`operand_events.py` accepte un journal chronologique par moteur, trames
déjà recalées. Déclarer les événements `ev` sur x=0, avec a = adresse
et v = valeur. Pour `store`, b est la largeur en octets, pc le producteur
et le suffixe optionnel `pr=...` son registre de retour. Ajouter juste après
chaque store ses événements `reg0` à `reg15` (même adresse, b = numéro,
pc = PR). Pour `operand`, b est le rang de la lecture dans le bloc.
La sonde accepte aussi les lignes ww avec PR de la surveillance native.

```bash
python3 tools/saturn_ref/operand_events.py port.log 06010000 10 50 --high >p.ev
python3 tools/saturn_ref/operand_events.py ref.log 06010000 10 50 --high >r.ev
build/deepeel desync evdiff p.ev r.ev --kinds reg3
build/deepeel desync evdiff p.ev r.ev --kinds rank
```

Le mot est de 32 bits, aligné, en ordre Saturn. Avec `--high`, suivre
les 16 bits de poids fort, y compris les stores de 16 bits à la base.
Le flux donne la trame de lecture dans f et celle de l’écriture dans t.
Une valeur incompatible arrête la conversion. `rank` compte à partir de
1 les écritures observées par trame et PR à cette adresse, pour les
captures avec registres. Comparer ce rang uniquement avec des sondes
couvrant les mêmes stores, réécritures identiques comprises. Une sonde
limitée aux changements peut manquer le dernier auteur d’une valeur.

### Comparer des registres SH-2 par instruction

Pour une sonde qui émet une ligne `regs TRAME PC PR R0 R1 … R15`
(trame décimale, autres champs hexadécimaux), sélectionner les mêmes
points dans les deux traces. Échantillonner avant chaque instruction
et utiliser le PC de cette instruction, corrigé du pipeline. La trace
REF_PCHIT standard ne fournit pas les seize registres.

```bash
python3 tools/saturn_ref/register_events.py port.log 6001234:3,7 >port.ev
python3 tools/saturn_ref/register_events.py ref.log 6001234:3,7 --offset 10 >ref.ev
build/deepeel desync evdiff port.ev ref.ev --kinds reg3
```

`--offset` soustrait des trames. `--caller` filtre le PR en hexadécimal.
Chaque événement conserve le PC et place le PR dans le champ adresse.
Les appels restent dans leur ordre de trace. Le temps est réduit à la
trame, sans mesure de cycles. Comparer les pointeurs séparément pour
contrôler que les appels portent sur les mêmes adresses.

Pour isoler par exemple le troisième passage où R10 vaut 06001000,
ajouter `--match 10=06001000 --rank 3` aux deux conversions. Le rang
commence à 1 après filtrage et repart à chaque couple PC/PR de chaque trame.
Plusieurs options `--match` imposent toutes leurs conditions avant le calcul du rang.

### Âge de la dernière écriture

Quand les instantanés et les écritures sont entrelacés dans le même
journal, sélectionner un registre juste après sa lecture, avec son
adresse effective vérifiée. Par exemple, pour R6 lu à R4 + 28 décimal
avec R4 égal à 06001000, au troisième passage par le PC choisi :

```bash
python3 tools/saturn_ref/register_events.py trace.log 6001234:6 \
  --match 4=06001000 --rank 3 --operand-address 0600101c >reads.ev
python3 tools/saturn_ref/operand_events.py reads.ev 0600101c 100 120 --age >port.ev
build/deepeel desync evdiff port.ev ref.ev --kinds age
```

Le premier outil conserve les lignes de stores et leurs registres
dans l’ordre du journal. Les stores doivent déjà être datés dans le
repère commun, car `--offset` décale uniquement les instantanés.
L’option `--age` ajoute la différence de trames entre lecture et
dernière écriture observée. Zéro signifie que les deux événements
appartiennent à la même trame. Une sonde limitée à un bloc ne voit
pas les autres producteurs. Contrôler la couverture des écritures et
l’absence de modification entre lecture et instantané.

Pour une addition sur 32 bits, `--subtract reg5` émet un événement
`delta` égal à la valeur écrite moins R5 au store, modulo 2³².
Le registre doit être capturé au store complet. Vérifier la sémantique
de l’instruction avant d’interpréter cette différence. Si la sonde
rapporte un PC avancé de quatre octets, `--pc-adjust -4` corrige le
PC du producteur et du delta, en laissant le PR inchangé.

Pour remonter une mise à jour qui relit la destination, ajouter
`--previous-via reg5` à operand_events.py si reg5 conserve cette lecture.
La sonde doit fournir les stores complets dans l’ordre et leurs registres.
Après validation du dernier store contre l’opérande, le convertisseur
vérifie l’avant-dernier contre le registre indiqué et projette son rang,
son PC et ses registres pour desync evdiff. Une valeur égale ne garantit
pas l’exhaustivité de la sonde. Exclure les changements intermédiaires
d’octets d’une écriture hôte et vérifier séparément les PC en slot de délai.
