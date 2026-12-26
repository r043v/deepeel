# Images des workers : du GPU du worker à la fenêtre, sans détour par le CPU

Proposé le 26 décembre 2026.

## Trajet

Avant : GPU → tampon du worker → mémoire partagée → tampon du superviseur → mise à l'échelle sur CPU
(`dp_canvas_tile`) → texture `SDL_Renderer`.

## Étapes

1. Essayé puis retiré : rendre directement dans la mémoire partagée gardait le tampon pris pendant tout le rendu
   (tuiles clignotantes). À refaire avec deux tampons alternés.

Mesure du 26 décembre (observation de l'outil, un worker, 60 s) : Vulkan et rendu logiciel donnent la même vitesse à
une image toutes les 500 ms ; à 16 ms, le logiciel perd environ 10 % sur Burning Rangers. La relecture ne coûte donc
pas aujourd'hui.
2. Superviseur : composer depuis la mémoire partagée sans la recopier (garder la tuile précédente si elle est prise).
3. Fenêtre de campagne en Vulkan : les tuiles deviennent des textures, la mise à l'échelle passe sur le GPU
   (à la place de `dp_canvas_tile` et de `SDL_Renderer` dans `gui/`). Sert aussi aux plateformes non Saturn.
4. Partage GPU entre processus : `VK_KHR_external_memory_fd`. Le superviseur alloue une image par tuile et passe le
   descripteur au worker, comme le `memfd` actuel ; le shader du worker y écrit, plus de relecture. Repli sur la
   mémoire partagée quand l'extension manque, quand le rendu est logiciel, ou sous Windows (`_win32` à part).

L'étape 4 n'a d'intérêt que si les mesures « avec et sans Vulkan » montrent que la relecture coûte.

## Journal dans la fenêtre (demandé le 26 décembre 2026)

Un panneau de lignes défilantes, comme un terminal, pour montrer ce qui se passe (lancements et fins de tâches,
snapshots, nouveautés, constructions). Faisable dès maintenant avec `dp_canvas_text` (tampon circulaire des dernières
lignes du superviseur) ; il suivra la fenêtre quand elle passera en Vulkan.
