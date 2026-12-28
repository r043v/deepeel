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
