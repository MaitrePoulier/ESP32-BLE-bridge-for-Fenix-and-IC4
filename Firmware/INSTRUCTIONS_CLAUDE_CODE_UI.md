# IC4 Bridge — instructions pour Claude Code : interface LVGL

Ce document décrit l'interface à coder dans le firmware de l'IC4 Bridge (ESP32 + écran MHS4001 3,95", 480 × 320, tactile). Il est la traduction de la maquette interactive validée « IC4 Bridge – maquette des écrans » : https://claude.ai/artifact/KXvPmt91C9DSEn7R7Q2bNs

Toutes les zones et tous les tests sont des valeurs de **vélo** (Schwinn IC4).

---

## 0. Règles de travail

1. **Lis d'abord le dépôt** : structure, `CLAUDE.md` s'il existe, l'écran actuel (« IC4 Bridge » avec les 3 lignes IC4 / Fenix / HRM 600 et les 4 cartes Power / Cadence / Distance / Heart rate), la pile BLE, le pilote d'écran et du tactile, la version de LVGL (**9.5**).
2. **Ne casse pas la logique BLE existante** (client FTMS de l'IC4, client HR de la HRM 600, serveur vers la Fenix). L'interface lit ses données ; elle ne les remplace pas. Si une donnée manque (par ex. intervalles RR), ajoute-la proprement dans la couche BLE.
3. Mets l'interface dans ses propres fichiers (par ex. `ui/ui_*.c|cpp`, un fichier par écran + un fichier de styles + un fichier de calculs). Les calculs (§ 6) doivent être des fonctions pures, testables sans écran.
4. Compile après chaque étape. Ne laisse pas le firmware dans un état qui ne compile pas.
5. Si une décision n'est pas couverte ici, demande-moi plutôt que d'inventer.
6. Ordre de travail suggéré : styles et polices → navigation par glissement → écran Connexions → écran Zone 2 → écran Zones de FC (+ sauvegarde NVS) → écran Intervalles → correction RR + DFA α1 (avec tests unitaires) → écran Test LT1.

---

## 1. Matériel et contraintes

| Élément | Valeur |
|---|---|
| Écran | MHS4001, 480 × 320, paysage |
| Tactile | probablement résistif (à vérifier dans le code) : prévoir des cibles ≥ 44 px et un glissement net |
| Boutons physiques | **aucun pour l'interface** : tout se fait au toucher |
| Carte microSD | **aucune** : pas d'export, tout est sauvegardé en flash (NVS) |
| LVGL | 9.5 |

---

## 2. Style général (look Garmin)

- Fond **noir pur** `#000000`, pas de cartes ni de dégradés.
- Séparateurs : lignes de 1 px `#444441` (lignes secondaires `#2C2C2A`).
- Texte principal blanc `#FFFFFF`, étiquettes grises `#B4B2A9`, texte discret `#888780`.

### Couleurs

| Usage | Couleur |
|---|---|
| FC zone 1 (gris pâle) | `#D8D4DE` |
| FC zone 2 (bleu) | `#1E7FD6` |
| FC zone 3 (vert) | `#3DBE5B` |
| FC zone 4 (orange) | `#F7A13A` |
| FC zone 5 (rouge) | `#F0504F` |
| Cadence, de bas en haut | `#F0504F`, `#F7A13A`, `#3DBE5B`, `#1E7FD6`, `#7B4FE0` |
| État connecté / OK | `#3DBE5B` |
| État en cours / attention | `#F7A13A` |
| État erreur | `#F0504F` |
| Boutons secondaires (fond) | `#1C1C1C`, bordure `#5F5E5A` |
| Boutons − / + (fond) | `#2C2C2A` |

### Polices

Générer avec `lv_font_conv` (ou l'outil en ligne de LVGL), en 4 bpp :

- **Barlow Condensed SemiBold** (chiffres) : 20, 24, 26, 30, 38, 40, 42, 52, 56, 80 px. Chiffres, `: . , – + % W /` et les lettres des unités `km`, `bpm`, `rpm`.
- **Barlow Regular / SemiBold** (texte) : 13, 14, 15, 16, 17, 18, 19, 20, 22, 24 px. Inclure les **accents français** et les symboles `α ₂ ≥ ♥ → – … ✓ « »`.
- Engrenage : utiliser `LV_SYMBOL_SETTINGS` (police de symboles LVGL) plutôt qu'un glyphe ⚙.

Si la flash manque, réduire le nombre de tailles (par ex. 52 → 56 partout) plutôt que de passer en Montserrat.

---

## 3. Structure commune

### 3.1 Bandeau du haut (tous les écrans) — y 0 à 40

- À gauche : nom de l'écran (18 px, gris).
- Juste après : **6 points de page** (6 px, espacés de 5 px), blanc pour l'écran courant, `#5F5E5A` pour les autres.
- À droite : **3 pastilles d'état** (10 px) IC4 / Fenix / HRM 600 — sauf sur l'écran Connexions —, puis l'**heure** `H:MM` (Barlow Condensed 24 px, blanc).
- Ligne de séparation en y = 40.
- Zone de contenu : y 41 à 320 (279 px).

### 3.2 Navigation par glissement

- Ordre des écrans (en boucle) : **1 Connexions → 2 Zone 2 → 3 Seuil → 4 VO₂ max → 5 Test LT1 → 6 Zones de FC** → Connexions.
- **Démarrage sur l'écran Connexions.**
- Glisser vers la gauche = écran suivant, vers la droite = précédent.
- Détection (sur le relâchement) : avec `dx = x_relâché − x_appuyé`, `dy = y_relâché − y_appuyé`

$$|dx| > 50\ \text{px} \quad\text{et}\quad |dx| > 1{,}5\,|dy|$$

  (on peut aussi utiliser `LV_EVENT_GESTURE`, mais vérifier que le seuil tient sur l'écran résistif).
- Un appui sans glissement doit rester un clic normal sur les boutons.
- Changer d'écran ferme les panneaux ouverts (réglages, résultat, fin de séance, confirmation).
- Transition : instantanée ou `lv_screen_load_anim` court (≤ 150 ms).

### 3.3 Panneaux (« overlays »)

Les réglages, le résultat du test, la fin de séance et la confirmation sont des panneaux noirs qui couvrent la zone de contenu (y 41 à 320), au-dessus de l'écran. Ils se ferment par leur bouton « OK », « Continuer » ou « Annuler ».

---

## 4. Les 6 écrans

### 4.1 Connexions

Trois lignes de 80 px (séparées par une ligne `#2C2C2A`) :

| Appareil | Pastille 18 px | Texte d'état (18 px, gris) | Extra à droite |
|---|---|---|---|
| IC4 | rouge / orange / vert | « Introuvable – nouvel essai dans X s » / « Recherche… » / « Connecté » | « FTMS » si connecté ; bouton **« Réessayer »** (44 px de haut) si introuvable |
| Fenix | orange / vert | « Diffusion – aucun client » / « Client connecté » | — |
| HRM 600 | rouge / orange / vert | « Introuvable… » / « Recherche… » / « Connecté » | « RR ✓ » quand des intervalles RR arrivent |

Nom de l'appareil en 24 px gras blanc. « Réessayer » relance immédiatement la recherche de l'IC4.

### 4.2 Zone 2 (écran principal d'entraînement)

- **Jauge FC** à gauche, centre (95, 196 − 28) dans la zone écran, rayon 70, trait 10 px à bouts ronds (voir § 6.1). ♥ au-dessus du chiffre, FC en Barlow Condensed 52 px, « bpm » dessous, puis « Zone N » (18 px).
- **Jauge cadence** à droite, centre (385, 168), mêmes dimensions, couleurs cadence (§ 6.2). Chiffre 52 px, « rpm », puis « Cadence ».
- **Colonne centrale** (x 180 à 300) : « Puissance » / valeur 40 px / « W », séparateur, « Distance » / valeur 40 px / « km ».
- **Rangée du bas** (y 276 à 320, 4 cases égales séparées par des lignes) :
  1. **« Terminer »** (13 px, orange `#F7A13A`, gras) et la durée dessous — c'est un bouton qui ouvre « Fin de séance ».
  2. « En zone 2 » et le temps cumulé (vert).
  3. « W/bpm » et la valeur en direct (2 décimales).
  4. « Calories » et la valeur.
- Si l'IC4 n'est pas connecté : puissance, cadence, W/bpm affichent `--` et le point de la jauge cadence est caché.

**Panneau « Fin de séance »** (2 colonnes de 3 lignes, valeur en Barlow Condensed 24 px) : Durée, En zone 2, Distance, W/bpm moyen, Calories, **Dérive cardiaque** (verte si < 5 %, orange sinon). Note sous le tableau : « Dérive : écart de W/bpm entre la 1re et la 2e moitié de la séance. Sous 5 % : bonne endurance. » Boutons « Continuer » (ferme) et **« Nouvelle séance »** (remet à zéro durée, distance, calories, temps en zone 2 et échantillons de dérive).

### 4.3 Seuil (intervalles au seuil sur le vélo ; écran nommé « Intervalles » jusqu’au 2026-12-22)

- **Bandeau de consigne** (x 14, y 50, 452 × 38, coins 6 px, texte 22 px gras centré). Textes et couleurs : voir § 6.7.
- **Jauge FC** à gauche (centre 95, 190), avec un **arc blanc de 4 px au rayon 84** qui marque la plage visée `[FC basse, FC haute]` (§ 6.1).
- Chiffre FC 52 px sous le centre.
- **Anneau de progression** à droite : centre (385, 184), rayon 64, piste `#2C2C2A` 10 px, progression de la couleur de la phase, départ à midi, sens horaire. Au centre : temps (Barlow Condensed 40 px) et sous-titre (14 px).
- **Colonne centrale** : « Cycle » / `k/N` (38 px), « Total » / durée totale (24 px).
- **Bas** (y 284 à 320) : résumé des réglages `150–160 bpm · 4:00 / 4:00 · 5×`, bouton pilule **Démarrer / Arrêter / Refaire** (vert / orange / vert), bouton engrenage → panneau de réglages.

**Panneau « Réglages des intervalles »** : titre + bouton « OK » vert, puis une grille de **2 colonnes × 3 lignes** ; chaque case = étiquette (14 px gris) et rangée `[−] valeur [+]` (boutons ronds 44 × 40). Note en bas : « Le temps compte seulement quand la FC est dans la plage. »

| Réglage | Défaut | Min | Max | Pas |
|---|---|---|---|---|
| Échauffement facile | 10:00 | 1:00 | 30:00 | 10 s |
| Haute intensité | 4:00 | 0:30 | 15:00 | 10 s |
| Pause | 4:00 | 0:30 | 15:00 | 10 s |
| Cycles | 5 | 1 | 20 | 1 |
| FC basse | 150 bpm | 100 | FC haute − 2 | 1 |
| FC haute | 160 bpm | FC basse + 2 | 210 | 1 |

### 4.4 VO₂ max (intervalles courts à temps fixe sur le vélo ; ajouté le 2026-12-22)

Séance de type 4 × 4 min (Helgerud) : **pilotée par l'horloge et la puissance**. La FC réagit 1 à 3 min en retard : elle est seulement affichée et mesurée, elle ne commande rien. La Fenix enregistre la séance (l'utilisateur appuie lui-même sur son bouton Lap) : **rien n'est sauvé** sur le bridge à part les réglages, et le résumé reste en RAM jusqu'à la séance suivante. Pas de règles de suggestion d'une séance à l'autre : c'est l'utilisateur (et son coach) qui ajuste.

- **Bandeau de phase** (x 14, y 50, 452 × 38, coins 6 px, texte 22 px gras centré) ; textes et couleurs : § 6.12.
- **Chrono de la phase** (temps restant) à gauche en Barlow Condensed 80 px, sous-titre 15 px dessous (« échauffement », « restant »…). Il passe à l'orange pendant les 3 dernières secondes avant un effort.
- **Puissance en direct** à droite en Barlow Condensed 80 px (moyenne sur 3 s), avec « W · cible X W » dessous. Couleur, calculée sur la **moyenne des 10 dernières secondes de la phase en cours** (sur l'IC4 la puissance varie de ± 10 à 15 W d'un coup de pédale à l'autre : sur 3 s, la couleur clignoterait) : verte dans la cible ± 5 %, orange au-dessus, bleue en dessous, grise sans IC4 (`--`).
- **Rangée de 4 cases** (y 182) : Moy. effort (W), ♥ FC, FC max effort, Cadence.
- À l'état **Prêt**, les 4 cases sont remplacées par **5 boutons de format** : `4×4`, `5×4`, `6×4`, `5×5`, `8×2` (effort / récupération : 4:00 / 3:00, sauf 8×2 : 2:00 / 2:00). Le format choisi est vert ; un appui règle cycles, effort et récupération (et les sauve).
- **Bas** (y 284 à 320) : résumé des réglages (`4 × 4:00 / 3:00 · 260 W`), puis boutons **Pause / Reprendre** et **Passer** (phase suivante tout de suite) pendant la séance, **Résumé** à la fin, pilule **Démarrer / Arrêter / Refaire** (vert / orange / vert), engrenage hors séance.

**Panneau « Réglages VO₂ max »** : grille de **3 colonnes × 3 lignes**. Note en bas : « Accél. : 20 s à la puissance d'effort à 6:00 et 8:00. FC max : stats seulement. »

| Réglage | Défaut | Min | Max | Pas |
|---|---|---|---|---|
| Échauffement | 10:00 | 1:00 | 30:00 | 30 s |
| Accélérations | Oui | Non | Oui | — |
| Retour au calme | 5:00 | 0:00 | 20:00 | 30 s |
| Effort | 4:00 | 2:00 | 6:00 | 15 s |
| Récupération | 3:00 | 1:00 | 5:00 | 15 s |
| Cycles | 4 | 2 | 8 | 1 |
| Puissance effort | 260 W | 100 | 600 | 5 |
| Puissance récup. | 120 W | 50 | 300 | 5 |
| FC max | 183 bpm | 150 | 220 | 1 |

**Panneau « Résumé VO₂ max »** (s'ouvre à la fin du retour au calme ou sur « Arrêter », et par le bouton « Résumé ») : une ligne par effort, 9 colonnes : **N°, W moy, W fin** (puissance moyenne de la dernière minute de l'effort), **% cible, rpm** (cadence moyenne), **FC moy, FC max, ≥ 90 %** (temps à ≥ 90 % de la FC max), **+60 s** (FC 60 s après la fin de l'effort). Ligne de bilan : `≥ 90 % FC max (165) : 9:05 · efforts 256 W · 1er → dernier −5,7 %`. Bouton « OK ». Une photo de ce panneau suffit pour en garder la trace.

### 4.5 Test LT1 (vélo)

- **Rangée du haut** (y 41 à 111) :
  - à gauche : nom de la phase (« Prêt », « Échauffement », « Palier k », « Terminé », 20 px gras) et dessous le bouton pilule **Démarrer / Arrêter / Refaire** + bouton engrenage (caché pendant le test) ;
  - au centre : temps restant (Barlow Condensed 42 px) et sous-titre : « rampe 120 → 150 W », « stabilisation (ignorée) » en orange pendant la 1re minute d'un palier, « mesure en cours » en vert ensuite ;
  - à droite : puissance actuelle (30 px) et « cible X W » (vert si `|P − cible| < 8 W`, orange sinon).
- **Milieu** : deux colonnes séparées par une ligne verticale.
  - « DFA α1 », valeur (56 px, 2 décimales) colorée : vert si α1 ≥ 0,75, orange si 0,5 ≤ α1 < 0,75, rouge sinon ; dessous « fenêtre 2 min · toutes les 5 s ».
  - « ♥ FC », valeur 56 px, « bpm ».
- **Barre α1** (x 30, y 232, 420 × 10) : vert de 1,2 à 0,75, orange de 0,75 à 0,5, rouge de 0,5 à 0,3 ; un triangle blanc au-dessus marque α1 (§ 6.5). Étiquettes « 0.75 · LT1 » et « 0.5 · LT2 » dessous.
- **Bas** (y 272 à 320) :
  - pendant le test : « Artefacts x,x % » (vert ≤ 5 %, rouge > 5 %) et à droite « Paliers utilisables : n », ou « **Palier : α1 peu fiables** » en rouge si le palier en cours a moins de 6 α1 fiables ;
  - un α1 dont la fenêtre dépasse 5 % d'artefacts (corrigés ou supprimés) est affiché en gris, sous-titre « signal faible / non utilisé » en rouge, sans curseur sur la barre ; il ne compte ni dans la moyenne du palier ni pour l'arrêt automatique. Un palier est exclu s'il a moins de 6 α1 fiables (modifié le 2026-12-21, avant : palier exclu si sa moyenne d'artefacts dépassait 3 %) ;
  - hors test : « Dernier : <date> · LT1 xxx bpm · xxx W » (ou « Aucun test enregistré ») et bouton « Résultat ».
- **Note importante** : l'IC4 a une résistance manuelle. L'appareil ne peut pas imposer la puissance ; il affiche la cible et je règle la molette.

**Panneau « Réglages du test LT1 »** (même grille que les intervalles) :

| Réglage | Défaut | Min | Max | Pas |
|---|---|---|---|---|
| Premier palier | 150 W | 50 | 400 | 5 W |
| Incrément | +15 W | 5 | 50 | 5 W |
| Durée des paliers | 4:00 | 2:00 | 10:00 | 10 s |
| α1 haut (régression) | 1,00 | α1 bas + 0,10 | 1,50 | 0,05 |
| α1 bas (régression) | 0,50 | 0,30 | α1 haut − 0,10 | 0,05 |

Note : « Rampe fixe 120 → 150 W en 10 min. Arrêt sur « Arrêter » ou α1 sous la borne basse pendant 30 s. »

**Panneau « Résultat du test LT1 »** (s'ouvre à la fin du test, ou par « Résultat ») :
- Titre + date.
- **« LT1 : xxx bpm · xxx W »** (22 px, vert), ou « Pas assez de paliers entre 1,0 et 0,5 » (bornes réelles).
- « LT2 (estimation, α1 = 0,5) : xxx bpm · xxx W » (15 px, gris).
- Tableau défilant : Palier | W | FC | α1 | Artef. %. Les paliers exclus (« 3 exclu ») et hors plage (« 2 hors plage ») sont en gris ; le % d'artefacts d'un palier exclu est en rouge.
- Boutons : « Appliquer aux zones » (seulement s'il y a un LT1), « OK ».
- **Confirmation** (petite boîte centrée) : « Mettre à jour la zone 2 ? — Haut de la zone 2 : 132 → 146 bpm (LT1 mesuré : 147 bpm). La zone 3 commencera à 147 bpm. » Boutons « Annuler » / « Confirmer ». Voir § 6.10.

### 4.6 Zones de FC

Cinq lignes de 54 px, sans défilement :
- barre verticale de la couleur de la zone (8 × 38, coins ronds) ;
- « Zone N » (19 px gras) et le rôle dessous (14 px gris) : Récupération, Endurance, Tempo, Seuil, Maximum ;
- bouton rond **−**, plage en Barlow Condensed 30 px (`118–132`, et `161 +` pour la zone 5), bouton rond **+**.

− / + déplacent **le début** de la zone d'un bpm ; la fin de la zone précédente suit (§ 6.3). Valeurs par défaut : **100–117, 118–132, 133–149, 150–160, 161 +**. Les jauges des autres écrans utilisent immédiatement les nouvelles bornes.

---

## 5. Sauvegarde (NVS / `Preferences`)

À sauvegarder en flash et recharger au démarrage :
- les 5 débuts de zone `Z1..Z5` ;
- les réglages des intervalles (échauffement, haute intensité, pause, cycles, FC basse, FC haute) ;
- les réglages VO₂ max (échauffement, accélérations, retour au calme, effort, récupération, cycles, puissances d'effort et de récupération, FC max) ;
- les réglages du test LT1 (premier palier, incrément, durée, α1 haut, α1 bas) ;
- l'historique des tests LT1 : au moins les 10 derniers `{date, LT1_bpm, LT1_W, LT2_bpm, LT2_W}` (et idéalement le tableau des paliers du dernier test).

Écrire seulement quand une valeur change (pas à chaque tick), pour ménager la flash.

---

## 6. Équations et algorithmes

### 6.1 Jauge segmentée (FC, cadence, intervalles)

Convention d'angles LVGL : 0° = 3 h, sens horaire (comme `lv_arc`). La jauge couvre 270°, de 135° (bas gauche) à 405° (bas droite), en **5 segments de 50°** séparés par des espaces de 4° :

$$\theta_{\text{début},i} = 135° + 54°\,i + 2°, \qquad \theta_{\text{fin},i} = \theta_{\text{début},i} + 50°, \qquad i = 0..4$$

Chaque segment est un `lv_arc` (ou `lv_canvas` / dessin `lv_draw_arc`) : `lv_arc_set_bg_angles(θdébut, θfin)`, partie indicateur et bouton cachés, `arc_rounded = true`, largeur 10 px, rayon 70.

Bornes des segments : `B = [B0, B1, B2, B3, B4, B5]`.
- FC : `B = [Z1, Z2, Z3, Z4, Z5, max(200, Z5 + 25)]`.
- Cadence : `B = [40, 70, 80, 95, 105, 130]` rpm.

Position du point pour une valeur `v` : trouver le segment `i` tel que `B_i ≤ v < B_{i+1}` (`i = 0` si `v < B1`, `i = 4` si `v ≥ B4`), puis

$$f = \operatorname{clamp}\!\left(\frac{v - B_i}{B_{i+1} - B_i},\ 0,\ 1\right), \qquad \theta = 135° + 54°\,i + 2° + 50°\,f$$

$$x = c_x + r\cos\theta, \qquad y = c_y + r\sin\theta \qquad (r = 70)$$

Le point est un cercle de 18 px de diamètre, rempli de la couleur du segment `i`, bordure noire de 3 px. La zone affichée est `i + 1`.

Arc blanc de la plage visée (écran Seuil) : rayon 84, épaisseur 4, de `θ(FC basse)` à `θ(FC haute)` (même formule).

### 6.2 Zone de FC

$$\text{zone}(HR) = \max\{\,k \in 1..5 : HR \ge Z_k\,\}\quad(\text{zone 1 si } HR < Z_2)$$

### 6.3 Édition des zones

Pour le début de la zone `k` (`Z1..Z5`), un appui `±1` est accepté seulement si :

$$Z_{k-1} + 2 \le Z_k \pm 1 \le Z_{k+1} - 2 \qquad (Z_0 + 2 := 40,\ Z_6 - 2 := 220)$$

Affichage : zone `k` = `Z_k – (Z_{k+1} − 1)`, zone 5 = `Z5 +`.

### 6.4 Écran Zone 2

- Temps en zone 2 : à chaque tick `Δt`, si l'IC4 est connecté et `zone(HR) = 2`, alors `T_Z2 += Δt`.
- Watts par battement :

$$\text{W/bpm} = \frac{P}{HR}$$

- **Dérive cardiaque** (découplage puissance / FC). Pendant la séance, prendre un échantillon `(P, HR)` toutes les 5 s quand l'IC4 est connecté. À la fin, couper la liste en deux moitiés égales (`n = ⌊N/2⌋`) :

$$EF_1 = \frac{\sum_{j=1}^{n} P_j}{\sum_{j=1}^{n} HR_j}, \qquad EF_2 = \frac{\sum_{j=n+1}^{N} P_j}{\sum_{j=n+1}^{N} HR_j}$$

$$\text{Dérive}\ (\%) = \frac{EF_1 - EF_2}{EF_1} \times 100$$

  Afficher avec un signe (`+3,2 %`). `—` si `n < 2`. Positive = la FC monte pour la même puissance.
- W/bpm moyen de la séance = `ΣP / ΣHR` sur tous les échantillons.
- Calories (si l'IC4 ne les fournit pas) : travail mécanique en kJ ≈ kcal dépensées (rendement ~24 %) :

$$\text{kcal} \mathrel{+}= \frac{P \cdot \Delta t}{1000}$$

- Distance : prendre celle de l'IC4 (FTMS Indoor Bike Data) si elle est fournie.

### 6.5 Barre α1 (écran Test LT1)

Position du triangle, pour une barre de 420 px allant de α1 = 1,2 (gauche) à 0,3 (droite) :

$$x = \operatorname{clamp}\!\left(420 \cdot \frac{1{,}2 - \min(\alpha_1, 1{,}2)}{0{,}9},\ 0,\ 420\right)$$

Segments : vert `[0, 210]`, orange `[213, 324]`, rouge `[327, 420]` px.

### 6.6 Correction des intervalles RR (HRM 600)

Source : champ RR de la caractéristique BLE Heart Rate Measurement `0x2A37` (unités de 1/1024 s → convertir en ms).

Pour chaque nouvel intervalle `RR_i`, avec `m_i` = médiane des 11 intervalles centrés sur `i` (ou des 11 derniers si on travaille en temps réel) :

$$\text{artefact si}\quad \frac{|RR_i - m_i|}{m_i} > 0{,}20$$

Correction :
- **Battement manqué** (`1,8 ≤ RR_i / m_i ≤ 2,2`) : remplacer `RR_i` par deux intervalles de `RR_i / 2`.
- **Battement en trop** (deux intervalles courts consécutifs dont la somme est à ±20 % de `m_i`) : les fusionner en un seul.
- **Autres cas** : remplacer `RR_i` par l'interpolation linéaire entre ses voisins valides (ou par `m_i`).

Compter chaque intervalle corrigé.

$$\text{\% artefacts} = \frac{\text{nb d'intervalles corrigés dans la fenêtre de 2 min}}{\text{nb total d'intervalles dans la fenêtre}} \times 100$$

### 6.7 DFA α1

Calculé **toutes les 5 s** sur les **RR corrigés des 2 dernières minutes** (`N` ≈ 200 à 350 battements) :

1. Moyenne : $\bar{x} = \frac{1}{N}\sum_{k=1}^{N} RR_k$
2. Série intégrée : $y(k) = \sum_{i=1}^{k} (RR_i - \bar{x}), \quad k = 1..N$
3. Pour chaque taille de boîte $n = 4, 5, \dots, 16$ battements :
   - couper `y` en $M = \lfloor N/n \rfloor$ boîtes consécutives sans chevauchement ;
   - dans chaque boîte, ajuster une droite par moindres carrés $\hat{y}(k) = a\,k + b$ ;
   - fluctuation :

$$F(n) = \sqrt{\frac{1}{M\,n} \sum_{\text{boîtes}} \sum_{k \in \text{boîte}} \big(y(k) - \hat{y}(k)\big)^2}$$

4. **α1 = pente** de la droite des moindres carrés de $\log_{10} F(n)$ en fonction de $\log_{10} n$, pour $n = 4..16$ :

$$\alpha_1 = \frac{\sum_n (u_n - \bar{u})(v_n - \bar{v})}{\sum_n (u_n - \bar{u})^2}, \qquad u_n = \log_{10} n,\ v_n = \log_{10} F(n)$$

Écrire des tests unitaires : bruit blanc (α1 ≈ 0,5), marche aléatoire intégrée (α1 ≈ 1,5), bruit 1/f (α1 ≈ 1,0).

### 6.8 Déroulement du test LT1

Machine à états : `IDLE → WARM → STAGE(k) → DONE`.

- **WARM** (600 s) : cible

$$P_{\text{cible}}(t) = 120 + 30 \cdot \min\!\left(1, \frac{t}{600}\right)\ \text{W}$$

- **STAGE k** (durée `D`, 240 s par défaut) : cible

$$P_k = P_1 + (k - 1)\,\Delta P \qquad (P_1 = 150\ \text{W},\ \Delta P = 15\ \text{W par défaut})$$

- Pas de limite de paliers.
- Toutes les 5 s (au moment du calcul d'α1), si `t_palier ≥ 60 s` (la 1re minute est ignorée), ajouter à l'accumulateur du palier : α1, FC, P, % artefacts.
- À la fin d'un palier, calculer ses moyennes :

$$\bar{\alpha}_k,\ \overline{HR}_k,\ \bar{P}_k,\ \overline{\text{art}}_k$$

- **Arrêt** : bouton « Arrêter », ou α1 < **α1 bas** (0,5) pendant 30 s consécutives (6 calculs). À l'arrêt, le palier en cours est gardé s'il a au moins 60 s de mesure (12 échantillons).

### 6.9 Calcul du LT1 et estimation du LT2

1. **Exclusion** : un palier avec $\overline{\text{art}}_k > 3\ \%$ est exclu (« exclu »).
2. **Plage** : un palier valide est gardé seulement si $\alpha_{\text{bas}} \le \bar{\alpha}_k \le \alpha_{\text{haut}}$ (1,0 et 0,5 par défaut). Les autres sont « hors plage ».
3. S'il reste **moins de 2 paliers** : pas de résultat, afficher « Pas assez de paliers entre 1,0 et 0,5 » (avec les bornes réelles).
4. Sinon, régression linéaire de α1 en fonction de la FC sur les paliers gardés (`x = HR_k`, `y = α_k`) :

$$m = \frac{\sum (x_k - \bar{x})(y_k - \bar{y})}{\sum (x_k - \bar{x})^2}, \qquad b = \bar{y} - m\,\bar{x}$$

$$HR_{LT1} = \frac{0{,}75 - b}{m}, \qquad HR_{LT2,\text{est.}} = \frac{0{,}5 - b}{m}$$

5. Même calcul avec `x = P_k` pour les watts :

$$P_{LT1} = \frac{0{,}75 - b_P}{m_P}, \qquad P_{LT2,\text{est.}} = \frac{0{,}5 - b_P}{m_P}$$

6. Arrondir à l'entier. Si `m = 0`, pas de résultat.
7. Sauvegarder `{date, HR_LT1, P_LT1, HR_LT2, P_LT2}` en NVS (§ 5). **Pas d'export.**

Exemple de la maquette : paliers 1 et 2 hors plage (α1 > 1,0), palier 3 exclu (artefacts), paliers 4 à 7 utilisés → LT1 ≈ 147 bpm · 218 W, LT2 estimé ≈ 160 bpm · 251 W.

### 6.10 Appliquer le LT1 aux zones

Le haut de la zone 2 passe juste sous la FC du LT1, donc la zone 3 commence au LT1 :

$$Z_3^{\text{nouveau}} = \operatorname{clamp}(HR_{LT1},\ Z_2 + 2,\ Z_4 - 2)$$

Toujours demander confirmation avant d'appliquer, puis sauvegarder et afficher brièvement « Zones mises à jour : zone 2 = Z2–(Z3 − 1) bpm ».

### 6.11 Intervalles au seuil

Machine à états : `IDLE → EASY → UP → ZONE → REST → (UP …) → DONE`, avec `inBand = (FC basse ≤ HR ≤ FC haute)`.

| État | Passage au suivant | Bandeau | Couleur du bandeau | Anneau |
|---|---|---|---|---|
| IDLE | « Démarrer » → EASY | « Prêt – touche Démarrer » | `#2C2C2A`, texte blanc | durée d'échauffement, gris |
| EASY | `t ≥ échauffement` → UP | « Facile » | `#D8D4DE`, texte noir | `t / échauffement`, temps restant |
| UP | `inBand` → ZONE | « Monte à 150–160 bpm » | orange | `T_zone / haute`, sous-titre « / 4:00 en zone » |
| ZONE | `T_zone ≥ haute` → REST | « En zone – tiens » si `inBand` (vert) ; sinon « Un peu trop haut » ou « Remonte à 150 bpm » (orange) | vert / orange | idem, vert si `inBand` |
| REST | `t ≥ pause` → cycle + 1 ; UP, ou DONE si cycle > N | « Ralentis – pause » | bleu `#1E7FD6`, texte blanc | `t / pause`, temps restant |
| DONE | « Refaire » → EASY | « Terminé – bravo » | `#2C2C2A` | « N× cycles faits » |

**Règle clé** : en ZONE, le temps ne compte **que** si la FC est dans la plage :

$$T_{\text{zone}} \mathrel{+}= \Delta t \quad \text{si inBand, sinon inchangé}$$

Anneau de progression : arc de `-90°` à `-90° + 360° · f`, avec `f` borné entre 0 et 1.

### 6.12 VO₂ max

Machine à états : `IDLE → WARM → EFFORT → REST → (EFFORT → REST …) → COOL → DONE`. Le dernier effort est suivi de sa récupération (pour mesurer la FC + 60 s), puis du retour au calme ; un retour au calme de 0:00 mène directement à DONE. « Pause » gèle l'horloge et les mesures ; « Passer » termine la phase en cours ; « Arrêter » mène à DONE en gardant les mesures.

| État | Durée | Cible | Bandeau | Couleur |
|---|---|---|---|---|
| IDLE | — | — | « Prêt – choisis le format » | `#2C2C2A` |
| WARM | échauffement | puissance récup. | « Échauffement » | zone 1, texte noir |
| WARM, accélération | 20 s à 6:00 et 8:00 | puissance effort | « Accélération – 260 W » | orange |
| EFFORT | effort | puissance effort | « Effort k/N » | zone 5 (rouge) |
| REST | récupération | puissance récup. | « Récupération k/N » | zone 2 (bleu) |
| COOL | retour au calme | puissance récup. | « Retour au calme » | zone 1, texte noir |
| DONE | — | — | « Terminé – bravo » | vert |
| 10 dernières s avant un effort | | | « Effort k/N dans X s » | orange |
| en pause | | | « Pause – touche Reprendre » | gris |

Une accélération n'a lieu que si elle se termine avant le compte à rebours du premier effort.

**Sons** : un bip aigu à 3, 2 et 1 s avant chaque effort ; notes montantes au début de chaque effort et de chaque accélération ; notes descendantes au début d'une récupération, du retour au calme et à la fin d'une accélération ; petit air à la fin (et le résumé s'ouvre).

**Mesures** (pauses exclues, par effort) :

$$P_{\text{moy}} = \frac{\sum P\,\Delta t}{\sum \Delta t}\ \text{(temps avec puissance valide)}, \qquad \%\,\text{cible} = \frac{P_{\text{moy}}}{P_{\text{effort}}}$$

- FC moyenne (pondérée par le temps) et FC max de l'effort ;
- temps à ≥ 90 % de la FC max, avec le test entier `10·HR ≥ 9·FC_max` (183 → 165 bpm) ;
- FC 60 s après la fin de l'effort (mesurée pendant la récupération ; absente si l'effort suivant commence avant).

**Bilan** : temps total ≥ 90 % sur les efforts, puissance moyenne des efforts (pondérée par le temps), et baisse du premier au dernier effort :

$$\text{baisse} = \frac{P_{\text{dernier}} - P_{\text{premier}}}{P_{\text{premier}}} \times 100\ \%\quad\text{(au moins 2 efforts)}$$

- cadence moyenne (pondérée par le temps) ;
- puissance de la dernière minute : moyenne glissante sur 60 s (cases de 1 s) vidée au début de l'effort ; si l'effort dure moins d'une minute (« Passer »), c'est la moyenne de tout l'effort.

Puissance en direct : chiffre = moyenne glissante sur 3 s (cases de 0,1 s) ; couleur = moyenne glissante sur 10 s (cases de 0,5 s) **vidée à chaque changement de phase**, pour qu'elle suive tout de suite la nouvelle cible. Dans la cible si `|P − cible| ≤ 5 % · cible`.

---

## 7. Heure

Afficher `H:MM`. Utiliser la source d'heure déjà présente dans le firmware ; s'il n'y en a pas, me demander (options : SNTP par Wi-Fi au démarrage, ou Current Time Service BLE de la Fenix si elle l'expose).

---

## 8. Vérification

- Captures de chaque écran (ou photo de l'appareil) comparées à la maquette.
- Tests unitaires des fonctions de calcul : correction RR, DFA α1, régression LT1, dérive, position des points de jauge, bornes des zones.
- Test sur le vélo : glissements fiables avec le tactile, pas de changement d'écran par erreur pendant l'effort, chiffres lisibles à distance.
