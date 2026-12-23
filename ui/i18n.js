// English is what the engine speaks; French is a dictionary over it. A text without a translation is shown as it is.
const french = {
  'Whole view': 'Vue entière', 'Save a picture': 'Enregistrer une image', 'Hide the interface': 'Masquer l’interface', 'Full screen': 'Plein écran', 'Help': 'Aide',
  'Change language': 'Changer de langue', 'Shape': 'Forme', 'Constant': 'Constante', 'Colour': 'Couleur', 'Light': 'Lumière', 'Camera': 'Caméra',
  'Iterations': 'Itérations', 'Power': 'Puissance', 'Roots': 'Racines', 'Relaxation a': 'Relaxation a', 'Density': 'Densité', 'Offset': 'Décalage', 'Cycling': 'Défilement',
  'Smooth bands': 'Dégradé continu', 'Interior glow': 'Lueur intérieure', 'c real': 'c réel', 'c imaginary': 'c imaginaire', 'Memory p': 'Mémoire p', 'Scale': 'Échelle',
  'Sphere fold': 'Pli sphérique', 'Twist': 'Torsion', 'First rotation': 'Première rotation', 'Second rotation': 'Seconde rotation', 'Detail': 'Détail',
  'Light azimuth': 'Azimut', 'Light elevation': 'Élévation', 'Soft shadows': 'Ombres douces', 'Ambient occlusion': 'Occlusion ambiante', 'Glow': 'Halo', 'Fog': 'Brume',
  'Field of view': 'Champ de vision', 'Depth of field': 'Profondeur de champ', 'Auto rotation': 'Rotation automatique',
  'Menger sponge': 'Éponge de Menger', 'Sierpiński tetrahedron': 'Tétraèdre de Sierpiński', 'Kaleidoscopic IFS': 'IFS kaléidoscopique', 'Quaternion Julia': 'Julia quaternionique', 'Phoenix': 'Phénix',
  'The set of every c whose orbit stays bounded. Zooms to 10²⁷ by perturbation.': 'L’ensemble des c dont l’orbite reste bornée. Zoom jusqu’à 10²⁷ par perturbation.',
  'One set for each constant c: drag the pad to travel through them.': 'Un ensemble par constante c : faites glisser le point sur la carte pour les parcourir.',
  'Absolute values fold the plane: ships, masts and rigging.': 'Les valeurs absolues plient le plan : navires, mâts et gréements.',
  'The Mandelbar: a conjugate at each step gives three-fold symmetry.': 'Le Mandelbar : un conjugué à chaque pas donne une symétrie d’ordre trois.',
  'A Julia set with memory: the previous point weighs on the next.': 'Un ensemble de Julia à mémoire : le point précédent pèse sur le suivant.',
  'Basins of attraction of the roots of unity under Newton\'s method.': 'Bassins d’attraction des racines de l’unité par la méthode de Newton.',
  'The Mandelbrot set\'s best known cousin in space.': 'Le cousin le plus connu de l’ensemble de Mandelbrot dans l’espace.',
  'Folds of a box and of a sphere, scaled: architecture without an architect.': 'Plis d’une boîte et d’une sphère, mis à l’échelle : une architecture sans architecte.',
  'A slice through a Julia set of quaternions.': 'Une coupe d’un ensemble de Julia de quaternions.',
  'Infinite surface, no volume: a cube carved for ever.': 'Surface infinie, volume nul : un cube évidé sans fin.',
  'The triangle of Sierpiński, raised to space.': 'Le triangle de Sierpiński, porté dans l’espace.',
  'Mirror folds between two rotations: an endless family of crystals.': 'Des plis en miroir entre deux rotations : une famille infinie de cristaux.',
  'z → zᵖ + c, c fixed': 'z → zᵖ + c, c fixé', 'v → vᵖ + c in spherical coordinates': 'v → vᵖ + c en coordonnées sphériques', 'q → q² + c in four dimensions': 'q → q² + c en quatre dimensions',
  'remove the cross of every cube': 'retirer la croix de chaque cube', 'fold towards the four vertices': 'plier vers les quatre sommets', 'fold, rotate, scale, repeat': 'plier, tourner, agrandir, répéter',
  'The whole set': 'L’ensemble entier', 'Seahorse valley': 'Vallée des hippocampes', 'Seahorse abyss, 10¹⁶': 'Abysse des hippocampes, 10¹⁶', 'Elephant valley': 'Vallée des éléphants',
  'Triple spiral': 'Triple spirale', 'A distant copy': 'Une copie lointaine', 'A copy hidden at 10¹⁴': 'Une copie cachée à 10¹⁴', 'Abyss, 10²⁴': 'Abysse, 10²⁴',
  'Dendrite and islands': 'Dendrites et îles', 'Douady\'s rabbit': 'Lapin de Douady', 'Dragon': 'Dragon', 'Spiral galaxies': 'Galaxies spirales', 'Lightning': 'Éclair',
  'The fleet': 'La flotte', 'The ship': 'Le navire', 'Masts and rigging': 'Mâts et gréement', 'The tricorn': 'Le tricorne', 'The phoenix': 'Le phénix', 'Three basins': 'Trois bassins',
  'Five basins': 'Cinq bassins', 'Over-relaxed': 'Sur-relaxé', 'The bulb': 'Le bulbe', 'Canyon': 'Canyon', 'Power three': 'Puissance trois', 'The box': 'La boîte', 'Cathedral': 'Cathédrale',
  'A slice of four dimensions': 'Une coupe en quatre dimensions', 'The sponge': 'L’éponge', 'Twisted': 'Torsadée', 'The tetrahedron': 'Le tétraèdre', 'Crystal': 'Cristal', 'Coral': 'Corail',
  'Ocean': 'Océan', 'Ember': 'Braise', 'Aurora': 'Aurore', 'Orchid': 'Orchidée', 'Ice': 'Glace', 'Prism': 'Prisme', 'Forest': 'Forêt', 'Sunset': 'Couchant', 'Graphite': 'Graphite',
  'perturbation': 'perturbation', 'distance': 'distance', 'complete': 'image complète', 'refining': 'affinage', 'moving': 'en mouvement', 'draft': 'brouillon', 'Saved:': 'Enregistré :',
  'The picture was not saved:': 'L’image n’a pas été enregistrée :', 'This is not a place: write two numbers.': 'Ce n’est pas un lieu : écrivez deux nombres.', 'Press H to bring the interface back': 'Appuyez sur H pour retrouver l’interface',
  'Exploring': 'Explorer', 'Drag': 'Glisser', 'Wheel': 'Molette', 'Arrows': 'Flèches', 'Right drag': 'Glisser à droite',
  'move the plane, turn a solid': 'déplacer le plan, tourner un solide', 'zoom about the pointer (Ctrl: finer)': 'zoomer sous le pointeur (Ctrl : plus fin)', 'move a solid\'s camera': 'déplacer la caméra d’un solide',
  'move, or turn': 'déplacer ou tourner', 'zoom': 'zoomer', 'next or previous fractal': 'fractale suivante ou précédente', 'whole view': 'vue entière', 'save a picture': 'enregistrer une image',
  'hide the interface': 'masquer l’interface', 'on a slider: ten times finer': 'sur un curseur : dix fois plus fin', 'Double click': 'Double clic', 'on a slider: its first value': 'sur un curseur : valeur initiale',
};
let language = navigator.language?.startsWith('fr') ? 'fr' : 'en';
try { language = localStorage.getItem('language') ?? language; } catch { /* no storage: the system's language */ }
export const current = () => language;
export function change() {
  language = language === 'fr' ? 'en' : 'fr';
  try { localStorage.setItem('language', language); } catch { /* kept for this session only */ }
  document.documentElement.lang = language;
}
export const t = text => language === 'fr' ? french[text] ?? text : text;
