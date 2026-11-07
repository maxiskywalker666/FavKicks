# FavKicks

Instrument AU / VST3 / Standalone (JUCE 8) qui génère des kicks inspirés des boîtes à rythmes Roland : 808, 909, 606, CR-78 et 707.

Les sons sont des modèles « inspirés », calibrés à l'oreille, pas des simulations de circuit. La TR-727 n'est pas incluse car elle n'a pas de grosse caisse.

## Compilation

JUCE 8.0.12 est inclus dans le dossier `JUCE/` (même organisation que LePlayer).

Avec CLion : ouvrir le dossier `FavKicks`, laisser CMake se configurer, puis lancer la cible `FavKicks_AU`, `FavKicks_VST3` ou `FavKicks_Standalone`.

En ligne de commande :

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target FavKicks_All RenderKicks
```

Le build copie le plugin dans `~/Library/Audio/Plug-Ins/Components` (AU) et `~/Library/Audio/Plug-Ins/VST3`. Dans Logic, ouvre le Gestionnaire de plug-ins si FavKicks n'apparaît pas, puis relance la validation.

Pour vérifier les sons sans DAW : la cible `RenderKicks` écrit un WAV par modèle dans le dossier passé en argument.

## Utilisation

- N'importe quelle note MIDI déclenche le kick. La vélocité agit sur le niveau, selon « Velocity Sens ».
- « Key tracking » : la hauteur suit la note jouée, C1 (note 36) correspondant à la hauteur d'origine.
- « Hit » déclenche un kick depuis l'interface. « Reset to original » remet tous les potards à leur valeur d'origine.

## Paramètres

Tous les potards sont relatifs au modèle choisi : à leur valeur par défaut, tu entends le son d'origine du modèle.

| Paramètre | Plage | Effet |
|---|---|---|
| Tune | ±24 demi-tons | Hauteur du corps |
| Decay | x0,25 à x4 | Longueur du kick |
| Attack / Click | x0 à x3 | Niveau du clic d'attaque |
| Tone | ±3 octaves | Fréquence de coupure du passe-bas de sortie |
| Level | -36 à +6 dB | Volume |
| Pitch Amount | x0 à x3 | Amplitude de la descente de pitch |
| Pitch Decay | x0,25 à x4 | Durée de la descente de pitch |
| Drive | 0 à 1 | Saturation ajoutée à celle du modèle |
| Velocity Sens | 0 à 1 | 0 : vélocité ignorée, 1 : niveau entièrement lié à la vélocité |

## Structure du code

- `Source/Dsp/` : moteur de synthèse, sans dépendance à JUCE.
  - `KickModels.cpp` : la table des cinq modèles. C'est là qu'il faut ajuster le caractère de chaque machine.
  - `KickVoice.cpp` : la synthèse d'un coup (oscillateur, enveloppes, clic, filtre, saturation, lo-fi).
  - `KickEngine.cpp` : gestion du redéclenchement (deux voix, avec un fondu rapide de l'ancienne).
- `Source/Parameters.cpp` : déclaration des paramètres.
- `Source/PluginProcessor.cpp` / `PluginEditor.cpp` : intégration JUCE et interface.
- `Tools/RenderKicks.cpp` : outil de rendu hors ligne pour les tests d'écoute.
