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
