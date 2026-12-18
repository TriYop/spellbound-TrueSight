# Spec technique – plugin de référencement DPF

Dec 15, 2026 · @Yvan

## Objectif et périmètre

Le plugin combine la mesure brute et le contrôle d'écoute de Metric AB avec l'aide à la décision de REFERENCE 3, dans un seul binaire DPF natif Linux. La mesure reste toujours visible ; les suggestions forment un calque qu'on peut désactiver.

- **Placement** : dernier insert du bus master, en stéréo, après les plugins de mesure et avant toute correction de casque ou d'enceintes.
- **Plateformes** : Linux d'abord (Ardour, Mixbus, Bitwig, Reaper, Carla), puis Windows et macOS.
- **Principe** : le plugin ne modifie jamais le signal du mix. Il ne fait que remplacer ce que l'on entend par la référence, ou par une version d'écoute (mono, M/S, bande isolée).
- **Hors périmètre v1** : surround et formats immersifs, mastering automatique, analyse en ligne ou dans le cloud.

## Ce qu'on reprend de chaque plugin

Metric AB apporte la rigueur d'écoute et l'affichage ; REFERENCE 3 apporte l'interprétation. Le plugin garde le plus complet des deux sur chaque point.

| Fonction | Metric AB 1.5 | REFERENCE 3 | Retenu |
| --- | --- | --- | --- |
| Références chargées | 16 | 12 | 16 emplacements + bibliothèque illimitée |
| Égalisation de loudness | 4 modes | Automatique | 4 modes + auto sur la section la plus forte |
| Lecture | Cue, boucle, latch, modes d'écoute | Basculement instantané | Cue, boucle, latch, synchro au transport hôte |
| Analyse | 5 modules, vues simple / double / superposée | Spectre, largeur stéréo, Level Line, phase, surcompression | L'union des deux, avec les 3 vues |
| Choix des références | Manuel | Suggestion des 4 plus proches dans la bibliothèque | Suggestion locale des 4 plus proches |
| Conseils | Aucun | Consignes écrites, courbe EQ cible, équilibre des stems, score Match % | Tous, en calque désactivable |
| A/B de chaînes | Non | Plugin compagnon REFSEND | Plugin compagnon « Send » |

Les noms commerciaux (REFSEND, Mix Instructor, Master Scope) ne sont pas repris : seules les fonctions le sont.

## Architecture

*Diagram: Seul run() touche l’audio en temps réel (architecture · 4 threads, 2 binaires)*

Le plugin principal répartit le travail sur quatre contextes : run() pour l'audio, un thread d'analyse, un worker pour tout ce qui est lent, et l'interface. Le plugin Send, placé avant la chaîne testée, alimente run() par mémoire partagée.

## Lecteur de références et bibliothèque

Les références sont décodées, rééchantillonnées et analysées hors du thread audio ; run() ne fait que lire des tampons déjà prêts.

- **Formats** : WAV, AIFF, FLAC, MP3 et Ogg Vorbis via dr\_wav, dr\_flac, dr\_mp3 et stb\_vorbis (en-têtes seuls, domaine public ou MIT-0). Opus en option via libopusfile.
- **Rééchantillonnage** : vers la fréquence de l'hôte avec libsamplerate (BSD) ou r8brain (MIT), relancé à chaque sampleRateChanged().
- **Mémoire** : une piste stéréo de 5 min à 48 kHz pèse environ 115 Mo en float32. Les 4 emplacements « chauds » sont donc entièrement en RAM ; les autres sont lus depuis le disque par le worker dans un tampon circulaire sans verrou. Le budget est réglable (1 Go par défaut).
- **Analyse au chargement** : LUFS intégré, LRA, true peak, spectre moyen en 1/3 d'octave, largeur et corrélation par bande, facteur de crête. Le résultat est mis en cache en JSON sous `~/.local/share/<nom>/cache`, indexé par un hash xxHash du fichier.
- **Bibliothèque** : index local des pistes avec tags libres (genre, descripteurs de mix), favoris affichés en premier, recherche par nom ou par tag.
- **Synchro** : 4 modes. *Libre* (la référence joue seule), *Suivi* (position calée sur le transport via getTimePosition()), *Cue* (relance au point de cue à chaque lecture), *Latch* (reprend là où on l'a quittée). Un décalage par référence permet d'aligner deux morceaux.
- **Boucles** : une boucle et jusqu'à 8 points de cue par référence, posés sur la forme d'onde.

## Égalisation de loudness et A/B

Le gain de compensation s'applique toujours à la référence, jamais au mix : ce que l'on entend du mix reste ce qui sera exporté.

- **Mesure** : ITU-R BS.1770-4 / EBU R128 (pondération K, gating absolu −70 LUFS et relatif −10 LU). Momentary sur 400 ms et short-term sur 3 s, calculés en temps réel dans run() par une implémentation maison sans allocation. Intégré et LRA calculés par libebur128 (MIT) dans le worker.
- **Modes de compensation** : LUFS intégré, LUFS short-term glissant, RMS, manuel. Plus un mode *section forte* qui cale sur le maximum short-term (le refrain, typiquement), car comparer une intro calme à un refrain fausse le jugement.
- **Application du gain** : rampe de 20 ms à chaque changement pour éviter les clics. Trim manuel de ±12 dB par référence.
- **Bascule A/B** : fondu à puissance constante, de 0 à 50 ms (10 ms par défaut). Déclenchement par clic, raccourci clavier ou paramètre automatisable « Source », donc pilotable en MIDI learn depuis l'hôte.
- **Modes d'écoute** : stéréo, mono, Mid, Side, gauche, droite. Ils s'appliquent identiquement au mix et à la référence.
- **Solo de bande** : 5 bandes par filtres Linkwitz-Riley d'ordre 4 (crossovers par défaut 120 Hz, 500 Hz, 2 kHz, 6 kHz, réglables), à phase minimale et sans latence.
- **Test à l'aveugle** (bonus) : A/B aléatoire, on vote, le plugin compte les bonnes réponses.

## Modules d'analyse

Six modules couvrent l'union des deux plugins ; chacun s'affiche en vue simple (mix seul), double (côte à côte) ou superposée (avec la courbe de différence).

| Module | Calcul | Affichage |
| --- | --- | --- |
| Spectre | FFT 8192 points, fenêtre de Hann, recouvrement 75 %, lissage 1/3 ou 1/6 d'octave, inclinaison +3 dB/oct pour que le bruit rose soit plat | Courbes mix / réf. + différence en dB |
| Équilibre tonal | Énergie moyenne par bande (5 bandes du solo, ou 31 tiers d'octave) | Barres et « ligne de niveau » des écarts |
| Stéréo | Ratio d'énergie Side/Mid par bande | Largeur par bande + vectorscope |
| Phase | Corrélation globale et par bande, perte de niveau en mono | Jauges de −1 à +1, alerte sous 0 |
| Dynamique | Facteur de crête court terme, PLR (pic / loudness), LRA ; alerte de surcompression quand le PLR du mix passe nettement sous celui de la référence (seuil réglable) | Histogramme et courbes dans le temps |
| Loudness | LUFS M / S / I, LRA, true peak suréchantillonné ×4 | Valeurs + historique défilant |

La pondération de la FFT ne s'applique qu'à la vue courbe, pas aux barres, comme dans Metric AB 1.4. Les FFT utilisent pffft (BSD), à environ 30 rafraîchissements par seconde.

## Moteur d'aide

Toute l'aide tourne en local et de façon déterministe, sauf l'équilibre des stems qui demande un modèle de séparation. Chaque conseil renvoie à la mesure qui le justifie.

**Score de proximité.** Un score sur 100 par axe, puis un score global pondéré (poids réglables) :

```latex
S_{axe} = 100 \cdot e^{-d_{axe}/\tau_{axe}} \qquad S = \frac{\sum_k w_k S_k}{\sum_k w_k}
```

- tonal : écart RMS en dB sur les 31 tiers d'octave, après normalisation de loudness ;
- stéréo : écart moyen de largeur par bande ;
- dynamique : écarts de PLR et de LRA ;
- loudness : écart de LUFS intégré.

Les constantes τ se calibrent sur un jeu de paires de morceaux jugées « proches » ou « éloignées » à l'oreille.

**Suggestion de références.** Chaque piste de la bibliothèque a un vecteur de caractéristiques : 31 tiers d'octave normalisés, largeur sur 5 bandes, PLR, LRA. Le mix accumule le même vecteur pendant la lecture. Le plugin propose les 4 pistes à plus courte distance euclidienne pondérée. Aucun apprentissage automatique n'est nécessaire.

**Consignes écrites.** Un moteur de règles avec seuils réglables et gabarits FR/EN. Exemple : si la bande 60–120 Hz dépasse la référence de plus de 2 dB, il écrit « Le bas est 2,4 dB plus fort que la référence entre 60 et 120 Hz ». Chaque consigne a un bouton *Écouter* qui active le solo de la bande concernée.

**Courbe EQ cible.** L'inverse de la différence spectrale lissée, limité à ±6 dB, est approché par 6 à 8 cloches paramétriques. Elle s'exporte en texte ou en JSON pour la recopier dans un EQ (LSP, x42-eq…), avec à côté la correction de largeur conseillée par bande.

**Équilibre des stems.** Côté mix, les niveaux relatifs voix / batterie / basse / reste viennent directement des bus (voir Analyse multi-bus). Côté références, le worker sépare les sources hors ligne, une seule fois par piste, avec un modèle Demucs exporté en ONNX et exécuté par ONNX Runtime. Il compare ensuite les parts de chaque famille.

## Plugin compagnon Send

Un second binaire DPF, très léger, placé avant la chaîne à tester, permet de comparer le signal avant et après cette chaîne à loudness égale.

- **Rôle** : Send copie son entrée dans une mémoire partagée et la laisse passer telle quelle. Le plugin principal peut alors faire entendre « avant chaîne » à la place de « après chaîne », avec la même égalisation de loudness que pour une référence.
- **Transport** : mémoire partagée POSIX (shm\_open + mmap) sous Linux et macOS, CreateFileMapping sous Windows. Un tampon circulaire SPSC sans verrou, avec un compteur de position en échantillons écrit à chaque bloc. Elle fonctionne même quand l'hôte isole les plugins dans des processus séparés (Bitwig, bridge de Reaper).
- **Canaux** : 16 canaux, choisis dans l'interface des deux plugins, pour comparer plusieurs chaînes dans une même session.
- **Latence de la chaîne** : compensée automatiquement par corrélation croisée entre les deux signaux, ou saisie à la main.
- **Ordre d'appel** : un hôte multithread peut appeler le plugin principal avant Send dans le même cycle. Le lecteur garde donc un bloc de marge et s'aligne sur le compteur de position, au prix d'un bloc de décalage sur la voie « avant ».

## Analyse multi-bus

Le plugin reçoit aussi les 8 bus du mix (les mixbus de Mixbus). Côté mix, il n'a donc plus besoin de séparer les sources : l'équilibre entre les familles se mesure directement, et chaque écart avec la référence peut être imputé à un bus précis.

**Deux façons de récupérer les bus**

| Méthode | Principe | Pour | Contre |
| --- | --- | --- | --- |
| Entrées multiples | 18 canaux (master + 8 bus stéréo) déclarés en groupes de ports DPF, alimentés par des envois sidechain | Alignement à l'échantillon, un seul plugin | Groupes de ports gérés en LV2, VST3 et CLAP seulement ; routage à vérifier dans Mixbus |
| Plugins Tap | Un mini-plugin sur chaque bus écrit en mémoire partagée (même mécanisme que Send) | Marche dans tout DAW, sans routage | Un bloc de marge, alignement par compteur de position |

Recommandation : les Tap par défaut, puisqu'ils réutilisent le code de Send et ne dépendent pas du routage de l'hôte. Les entrées multiples viennent en option pour les DAW qui gèrent bien les sidechains.

**Ce que ça apporte**

- **Équilibre des stems exact côté mix** : chaque bus reçoit un rôle (voix, batterie, basse, harmonie, autre). La séparation de sources n'est plus nécessaire que pour les références, une seule fois et mise en cache.
- **Contribution par bande** : la part de chaque bus dans le mix se calcule par projection sur la somme, ce qui reste juste même quand les bus sont corrélés. Les parts somment à 1.

```latex
c_{i,b} = \frac{\sum_{k \in b} \mathrm{Re}\left(X_{i,k}\,\overline{S_k}\right)}{\sum_{k \in b} |S_k|^2} \qquad S = \sum_i X_i
```

- **Consignes ciblées** : au lieu de « le bas est 2 dB trop fort », l'assistant écrit « le bus Basse fournit 70 % de l'énergie entre 60 et 120 Hz : baisse-le de 1,5 dB ou creuse vers 80 Hz ».
- **Masquage** : recouvrement d'énergie entre paires de bus, par bande. Exemple : guitares contre voix entre 2 et 4 kHz, ou basse contre kick dans le grave.
- **Stéréo et phase par bus** : largeur de chaque bus et corrélation entre bus, pour repérer celui qui fragilise la compatibilité mono.
- **Effet du traitement master** : la somme des bus est comparée à l'entrée du master, ce qui isole ce qu'apporte la chaîne du bus master.

**Coût** : 8 analyses de plus. Les FFT des bus tournent à cadence réduite (environ 10 par seconde) sur le thread d'analyse ; run() ne fait que copier les blocs. Une vue « Bus » s'ajoute à l'interface : barres de contribution par bande, matrice de masquage, rôle de chaque bus.

## Paramètres, état et formats

Les réglages d'écoute sont des paramètres automatisables ; les références et les cues sont des états DPF sauvegardés avec la session.

**Formats** : LV2, VST3 et CLAP en priorité, plus le mode JACK autonome pour les tests. VST2 (en-têtes BSD de DPF, sans SDK Steinberg) et AU en option pour Windows et macOS. Build CMake.

| Paramètre | Type | Plage | Auto. |
| --- | --- | --- | --- |
| Source (mix / réf. / avant chaîne) | Énum. | 3 valeurs | Oui |
| Emplacement de référence | Entier | 1–16 | Oui |
| Mode de loudness | Énum. | Intégré, short-term, section forte, RMS, manuel | Non |
| Mode d'écoute | Énum. | Stéréo, mono, Mid, Side, G, D | Oui |
| Solo de bande | Énum. | Off, 1–5 | Oui |
| Durée du fondu | Réel | 0–50 ms | Non |
| Trim de la référence | Réel | ±12 dB | Oui |
| Synchro | Énum. | Libre, suivi, cue, latch | Non |

**Paramètres de sortie** (`kParameterIsOutput`) : LUFS M / S / I du mix et de la référence, true peak, corrélation, score global. L'hôte peut les afficher ou les enregistrer.

**États** : `DISTRHO_PLUGIN_WANT_STATE` et `DISTRHO_PLUGIN_WANT_FULL_STATE` activés. Chaque emplacement est un état de type chemin de fichier (`kStateIsFilenamePath`), ce qui donne accès au sélecteur de fichiers de l'hôte en LV2. S'y ajoutent les cues, boucles, décalages, poids du score et la vue active. Les chemins sont stockés relatifs à la session quand c'est possible ; un fichier introuvable passe l'emplacement en rouge avec un bouton *Relocaliser*. Les analyses restent dans le cache disque, jamais dans la session.

## Interface

L'interface utilise DGL avec NanoVG (OpenGL), avec des widgets dessinés sur mesure pour les courbes et les jauges. Dear ImGui (via DPF-Widgets) sert au prototypage rapide des premiers jalons.

- **Disposition** : en haut, les 16 emplacements (glisser-déposer), le grand bouton A/B et le mode de loudness. Au centre, des onglets Spectre, Stéréo, Phase, Dynamique, Loudness et Assistant. En bas, la forme d'onde de la référence avec cues et boucle.
- **Mode compact** : une barre réduite avec emplacements, bouton A/B, LUFS et score global, pour laisser le plugin ouvert en permanence.
- **Chargement de fichiers** : par glisser-déposer quand pugl et l'hôte le permettent ; sinon `requestStateFile()`, qui ouvre le sélecteur de l'hôte, ou le navigateur de fichiers de DGL.
- **Taille** : redimensionnable, prise en compte du facteur d'échelle HiDPI.
- **Données d'analyse** : les spectres sont des tableaux, trop volumineux pour transiter par des paramètres. L'interface lit donc directement la mémoire du plugin (`DISTRHO_PLUGIN_WANT_DIRECT_ACCESS`). Sans accès direct, elle se limite aux jauges alimentées par les paramètres de sortie.
- **Accessibilité** : palette lisible par les daltoniens pour distinguer le mix de la référence, et un trait plein ou pointillé en plus de la couleur.

## Contraintes temps réel et performances

run() ne fait ni allocation, ni verrou, ni accès disque, ni appel système. Cible : moins de 2 % d'un cœur à 48 kHz avec un tampon de 256 échantillons, interface fermée (à mesurer dès le jalon 1).

- **Dans run()** : copie du bloc du mix vers la FIFO d'analyse, lecture de la référence, gain et fondu, matrice d'écoute, filtres du solo de bande, loudness momentary et short-term, true peak.
- **Thread analyse** : FFT, statistiques par bande, score. Il est détenu par l'instance du plugin, donc il tourne même interface fermée pour alimenter les paramètres de sortie.
- **Thread worker** : décodage, rééchantillonnage, analyse hors ligne, cache, séparation de sources. Il communique avec run() uniquement par échange atomique de pointeurs vers des tampons immuables.
- **Latence** : zéro sur le chemin du mix. Si un mode à phase linéaire est ajouté plus tard, il sera déclaré via setLatency().

**Validation** : lv2lint, clap-validator et pluginval (VST3). Essais dans Carla, Ardour/Mixbus, Bitwig et Reaper. Tests unitaires de loudness et de true peak sur les signaux de test EBU Tech 3341 et 3342.

## Jalons

Chaque jalon donne un plugin utilisable : l'A/B à loudness égale arrive dès le jalon 3, l'aide après la mesure.

1. **Squelette** : build CMake, LV2 / VST3 / CLAP / JACK, passthrough, états, CI.
2. **Lecteur** : chargement, décodage, rééchantillonnage, 16 emplacements, fondu A/B, synchro, cues et boucle.
3. **Loudness** : BS.1770 complet, 5 modes de compensation, tests EBU.
4. **Analyse** : les 6 modules et les 3 vues, modes d'écoute, solo de bande.
5. **Bibliothèque** : index, tags, cache, suggestion des 4 références.
6. **Assistant** : score, consignes, courbe EQ cible et export.
7. **Send** : second binaire, mémoire partagée, compensation de latence.
8. **Équilibre des stems** : intégration ONNX, en expérimental.
9. **Publication** : paquets Linux, Windows et macOS, validation, documentation.

## Risques et questions ouvertes

Le risque principal est l'équilibre des stems ; le reste relève d'un travail DSP classique.

- **Séparation de sources** : poids du modèle, temps de calcul sur CPU et licence des poids à vérifier avant d'embarquer Demucs.
- **Accès direct** : il n'est pas disponible dans tous les formats ni tous les hôtes (FEATURES.md de DPF). Sans lui, pas de spectre dans l'interface.
- **Mémoire** : 16 références longues en RAM dépassent vite 1 Go ; le streaming disque doit être testé tôt.
- **Send** : comportement à vérifier hôte par hôte quand le traitement est réparti sur plusieurs threads.
- **Calibrage** : les seuils des consignes et les constantes du score demandent un jeu d'écoutes de référence.
- **Nom du plugin** : à choisir.
- **Licence** : GPL, ISC ou propriétaire ? DPF permet les deux, mais certaines bibliothèques choisies limitent les options.
- **Suite Spellbound** : faut-il intégrer le plugin à la suite, avec son identité visuelle ?

## Sources

- [Metric AB, Plugin Alliance](https://www.plugin-alliance.com/products/metric-ab) et [notes de la version 1.4](https://plugin-alliance.com/en/blog/blogpost/items/adptr-audio-metric-ab-version-1-4-update.html)
- [Metric AB, KVR Audio](https://www.kvraudio.com/product/adptr-audio-metric-ab-by-plugin-alliance)
- [REFERENCE 3 : vue d'ensemble, Mastering The Mix](https://www.masteringthemix.com/pages/reference-everything-you-need-to-know)
- [Sortie de REFERENCE 3, KVR Audio](https://www.kvraudio.com/news/mastering-the-mix-releases-reference-3-66584)
- [DPF sur GitHub](https://github.com/DISTRHO/DPF) et [FEATURES.md](https://git.kx.studio/DISTRHO/DPF/src/branch/web-ui/FEATURES.md)
