# Configurer Home Assistant

Ce guide facultatif ajoute le robot à Home Assistant, pour tes tableaux de bord et tes automatisations : lance une session de jeu, range la baguette, suis son activité, sa programmation et ses mises à jour. Choisis une des deux connexions, configure-la en 5 à 10 minutes, puis copie le [tableau de bord tout prêt](#tableaux-de-bord-tout-prêts) qui va avec.

## Ce qu'il te faut

| Quoi | Remarques |
|------|-----------|
| Un Home Assistant qui tourne | 2026.10 ou plus récent pour l'intégration native ; n'importe quelle version récente pour la connexion MQTT. |
| Un compte GitHub, ou un broker MQTT | Un compte GitHub gratuit pour l'intégration native (le Marketplace en a besoin pour ajouter l'intégration), ou un broker MQTT (l'app Mosquitto broker) pour la connexion MQTT. |
| Le robot sur ton Wi-Fi | Installé à l'[étape 3](install.fr.md), sur le même réseau que Home Assistant. |

Rien à acheter pour cette étape. **[Liste complète des pièces →](bom.fr.md)**

<!-- video: connecting the robot to Home Assistant -->
Photos et vidéo bientôt.

## Choisir ta connexion

**Tu hésites ? Prends l'intégration native.**

| | Intégration native | Connexion MQTT |
|---|---|---|
| **Prends-la si** | Tu n'utilises pas MQTT | Tu utilises déjà MQTT (Zigbee2MQTT, Tasmota…), ou tu ne veux pas connecter de compte GitHub |
| **Il te faut** | Home Assistant 2026.10 ou plus récent, un compte GitHub gratuit | Un broker MQTT (l'application Mosquitto broker) |
| **Noms des entités** | Dans la langue de Home Assistant | En anglais |
| **Mises à jour du robot** | Installées depuis Home Assistant | Annoncées dans Home Assistant, installées depuis la page du robot |
| **Carte joystick** | Oui | Non |

Les deux donnent les mêmes entités, suivent les mêmes règles de sécurité et restent sur ton réseau local. La connexion MQTT ne va pas disparaître : si elle marche déjà chez toi, garde-la.

> [!WARNING]
> N'utilise qu'une seule connexion par robot, sinon Home Assistant l'affiche deux fois, avec un second jeu d'entités qui finissent par `_2`.

<details markdown="1">
<summary>Passer d'une connexion à l'autre</summary>

Retire d'abord l'ancienne :

- **Connexion MQTT :** décoche **Activé** dans Réglages → Réseau → Home Assistant sur le robot, puis supprime l'appareil dans Home Assistant.
- **Intégration native :** supprime son entrée dans **Paramètres → Appareils et services → CatWandConnect**.

</details>

## Intégration native

[`vistorx/ha-catwandconnect`](https://github.com/vistorx/ha-catwandconnect) s'installe depuis le Marketplace de Home Assistant (HACS, avant Home Assistant 2026.11).

### Avant de commencer

- Un compte **administrateur** dans Home Assistant, et **Home Assistant 2026.10 ou plus récent** (**Paramètres → À propos** affiche la version).
- Un **compte GitHub** gratuit : Home Assistant le demande la première fois que tu ajoutes un dépôt personnalisé, et ne lit que des informations publiques.
- **Avec Home Assistant 2026.10 seulement** : [HACS installé](https://hacs.xyz/docs/use/) (guide en anglais).
- Le robot sur le même réseau, avec le **firmware 0.2.0-beta.2 ou plus récent** (affiché dans ses Réglages → Infos ; [mets-le à jour](install.fr.md#mettre-à-jour-compiler-depuis-les-sources) si besoin).

### 1. Installer l'intégration

[![Ouvrir l'intégration CatWandConnect dans ton Home Assistant.](https://my.home-assistant.io/badges/marketplace_repository.svg)](https://my.home-assistant.io/redirect/hacs_repository/?owner=vistorx&repository=ha-catwandconnect&category=integration)

1. Clique sur le bouton ci-dessus. La première fois, saisis l'adresse de ton Home Assistant.
2. Confirme l'ajout du dépôt personnalisé. Si Home Assistant te demande de connecter GitHub, suis ses étapes, puis clique de nouveau sur le bouton.
3. Sur la page de l'intégration, clique sur **Installer**, puis encore sur **Installer** pour confirmer la version.
4. Si Home Assistant demande un redémarrage (une réparation dans **Paramètres**), redémarre-le.

Home Assistant te propose tout seul les mises à jour de l'intégration quand une nouvelle version sort.

<details markdown="1"><summary>Le bouton ne marche pas, ou tu préfères le faire à la main</summary>

1. Ouvre **Paramètres → Marketplace**, puis le bouton d'ajout depuis un lien (*Add from link*), en haut à droite.
2. Colle `https://github.com/vistorx/ha-catwandconnect` et valide. Si Home Assistant demande le type, choisis l'intégration.
3. Ouvre **CatWandConnect** dans la liste et clique sur **Installer**.

</details>

<details markdown="1"><summary>Home Assistant 2026.10, avec HACS</summary>

Le bouton ouvre alors HACS. À la main :

1. Ouvre **HACS** dans la barre latérale, les trois points en haut à droite → **Dépôts personnalisés**.
2. Ajoute `https://github.com/vistorx/ha-catwandconnect` avec le type **Intégration**.
3. Cherche **CatWandConnect** dans HACS, ouvre-le et clique sur **Télécharger**, deux fois.
4. Redémarre Home Assistant : **Paramètres → Système**, l'icône d'alimentation en haut à droite → **Redémarrer Home Assistant**.

</details>

<!-- screenshot: Intégration native, step 1 -->

### 2. Ajouter le robot

1. Va dans **Paramètres → Appareils et services**.
2. En général, le robot attend sous *Découverts*, sous son nom : clique sur **Ajouter**, puis **Valider**.
3. S'il n'y est pas, [lance l'ajout de CatWandConnect](https://my.home-assistant.io/redirect/config_flow_start/?domain=catwandconnect) (ou **Ajouter une intégration** en bas à droite, puis cherche **CatWandConnect**), et saisis l'adresse du robot : son adresse `.local` (affichée dans Réglages → Réseau, par exemple `catwandconnect-3f9a.local`) ou son adresse IP, par exemple `192.168.1.20`.
4. **Code PIN des réglages** : si tu en as défini un dans les Réglages du robot, Home Assistant le demande une fois. Sans code PIN, il n'y a rien à saisir. Un code incorrect est signalé et tu peux réessayer ; après trop d'essais, attends le temps affiché.
5. Choisis une pièce si tu veux, puis **Terminer**.

Si le firmware du robot est trop ancien, l'ajout s'arrête avec *Le firmware de ce robot est trop ancien pour l'intégration* : [mets le robot à jour](install.fr.md#mettre-à-jour-compiler-depuis-les-sources) en 0.2.0-beta.2 ou plus récent, puis ajoute-le à nouveau.

Le robot n'est ajouté qu'une fois, même s'il est découvert de nouveau ; quand ta box lui donne une nouvelle adresse IP, l'intégration le suit.

<!-- screenshot: Intégration native, step 2 -->

### 3. Vérifier ses entités

Va dans **Paramètres → Appareils et services → CatWandConnect**, puis sur l'appareil du robot. Les entités principales :

| Entité | Rôle |
|--------|------|
| Session de jeu | Interrupteur. Allumé, il lance une session de jeu ; éteint, il l'arrête et range la baguette. Si le robot refuse, un message dit pourquoi. |
| Durée de session | La durée de la prochaine session de jeu, 1–60 min. |
| Ranger | Bouton. Range la baguette, quoi que fasse le robot. |
| Vitesse | Le curseur de vitesse de l'écran principal du robot. |
| Programmation | Interrupteur. Éteint, il met tous les créneaux en pause, pour les vacances. Les créneaux se règlent sur la page du robot. |
| Prochaine session de jeu | Quand le prochain créneau commence. |
| Firmware | Te prévient quand une nouvelle version sort, et **Installer** met le robot à jour (pas pendant une session de jeu ou une calibration). |

Les commandes venant de Home Assistant suivent les mêmes limites que le téléphone. Quand le robot est éteint, ses entités sont indisponibles et reviennent toutes seules.

**Quand tu changes le code PIN du robot**, clique sur **Reconfigurer** en haut de **Paramètres → Appareils et services** et saisis le nouveau.

<details markdown="1">
<summary>Les autres entités, et les valeurs pour tes automatisations</summary>

| Entité | Rôle |
|--------|------|
| Position horizontale, Position verticale | Où se trouve chaque axe, en degrés. Changer la valeur y déplace l'axe, dans les limites de course. |
| Vitesse maximale horizontale, Vitesse maximale verticale | Les réglages du robot, 10–360 °/s. Une valeur inférieure ou égale à la vitesse minimale ramène la minimale à son dixième. |
| Activité | `idle`, `manual`, `stowing`, `calibrating`, `tuning_speed` ou `playing`. |
| Fin de la session de jeu | Quand la session de jeu en cours se termine, affiché « dans 7 minutes ». *Inconnu* quand aucune ne tourne. |
| Sessions aujourd'hui | Les sessions de jeu lancées depuis minuit. |
| Sessions automatiques | Interrupteur. Éteint, il refuse toute session que le robot lancerait tout seul. Celles lancées à la main, depuis Home Assistant ou par tes automatisations passent toujours. |
| Session de jeu (événement) | Se déclenche à chaque `started` (démarrée), `ended` (terminée), `stopped` (arrêtée) ou `refused` (refusée), avec une `source` et une `reason` (raison). |

Les attributs de l'événement :

- **`source`** : `device_interface`, `home_assistant_mqtt`, `home_assistant_native`, `schedule`, ou `stop_button` pour le [bouton d'arrêt](wiring.fr.md#bouton-darrêt).
- **`reason`** pour `stopped` : `stop`, `stow`, `manual_control`, `calibration`, `speed_tuning`.
- **`reason`** pour `refused` : `busy`, `not_calibrated` et, pour un créneau, `rest_time`, `daily_limit`, `quiet_hours`, `automatic_off`.

Sessions aujourd'hui et Prochaine session de jeu demandent que le robot ait l'heure : l'intégration la lui donne en se connectant.

</details>

<details markdown="1">
<summary>Il manque une entité ? Les versions nécessaires</summary>

Une entité que tes versions n'ont pas n'est pas créée ; elle apparaît toute seule après la mise à jour.

| Entité | Firmware du robot | Intégration native |
|--------|-------------------|--------------------|
| Firmware | 0.2.0-beta.4 ou plus récent | 0.2.0 ou plus récente |
| Vitesse, Fin de la session de jeu | N'importe lequel avec l'intégration native ; 0.3.0-beta.1 ou plus récent en MQTT | Plus récente que la 0.2.0 |
| Événement Session de jeu, Sessions aujourd'hui | 0.3.0-beta.1 ou plus récent | Plus récente que la 0.2.0 |
| Programmation, Sessions automatiques, Prochaine session de jeu | 0.3.0-beta.3 ou plus récent | Plus récente que la 0.2.0 |

</details>

<!-- screenshot: Intégration native, step 3 -->

## Connexion MQTT

Le robot et Home Assistant s'échangent des messages par un petit service qui tourne à côté de Home Assistant, le *broker* MQTT. Compte une dizaine de minutes.

Tu utilises déjà MQTT (Zigbee2MQTT, Tasmota…) ? [Crée un utilisateur](#3-créer-un-utilisateur-pour-le-robot), puis passe à l'[étape 5](#5-connecter-le-robot).

### 1. Vérifier les prérequis

- **Home Assistant OS** (un Home Assistant Green ou Yellow, un Raspberry Pi, une machine virtuelle). Pour le vérifier : **Paramètres → À propos**, ligne *Type d'installation*. Sur **Home Assistant Container** ou **Core**, il n'y a pas de menu *Applications* : installe toi-même un broker Mosquitto (par exemple son image Docker) et passe à l'[étape 4](#4-ajouter-lintégration-mqtt).
- Un compte **administrateur** dans Home Assistant.
- Le robot **installé et sur ton Wi-Fi** ([Installer le logiciel](install.fr.md)), sur le même réseau que Home Assistant.
- L'**adresse IP** de Home Assistant : **Paramètres → Système → Réseau**, sous *Adaptateur réseau*, par exemple `192.168.1.124`. Note-la pour l'étape 5. Donne-lui une adresse fixe dans ta box (une *réservation DHCP*) pour qu'elle ne change jamais.

<!-- screenshot: Connexion MQTT, step 1 -->

### 2. Installer le broker MQTT

1. Dans Home Assistant, va dans **Paramètres → Applications → Installer une application** (appelées *Modules complémentaires* avant Home Assistant 2026.2).
2. Cherche **Mosquitto broker** et ouvre-le.
3. Clique sur **Installer**, patiente, puis active **Démarrer au démarrage** et clique sur **Démarrer**.
4. Ouvre l'onglet **Journal** : au bout de quelques secondes, il doit se terminer sans erreur.

Laisse son onglet *Configuration* tel quel : le broker accepte les utilisateurs de Home Assistant, c'est ce qu'utilise l'étape 3.

<!-- screenshot: Connexion MQTT, step 2 -->

### 3. Créer un utilisateur pour le robot

Le broker refuse les connexions anonymes : le robot a besoin de son propre identifiant.

1. Active le **Mode avancé** : clique sur ton nom en bas à gauche, puis active *Mode avancé* (sinon l'onglet *Utilisateurs* est caché).
2. Va dans **Paramètres → Personnes → Utilisateurs** et clique sur **Ajouter un utilisateur**.
3. Remplis :
   - **Nom d'affichage** : `CatWandConnect` ;
   - **Nom d'utilisateur** : `catwandconnect` (pas `homeassistant` ni `addons` : le broker les réserve) ;
   - **Mot de passe** : un nouveau mot de passe, utilisé seulement par le robot. Note-le pour l'étape 5.
4. Laisse **Administrateur** désactivé, puis clique sur **Créer**.

Cet utilisateur ne se connecte jamais à l'interface de Home Assistant ; il permet seulement au robot de parler au broker.

<!-- screenshot: Connexion MQTT, step 3 -->

### 4. Ajouter l'intégration MQTT

C'est ce qui relie Home Assistant lui-même au broker.

1. Va dans **Paramètres → Appareils et services**.
2. En général, **MQTT** attend sous *Découverts* : clique sur **Ajouter**, puis **Valider**.
3. S'il n'y est pas : **Ajouter une intégration** en bas à droite, cherche **MQTT**, choisis **MQTT**, et confirme le broker Mosquitto.
4. **MQTT** apparaît maintenant dans la liste des intégrations, sans erreur.

Laisse *Activer la découverte* coché et le préfixe de découverte à `homeassistant` (les valeurs par défaut) : c'est là que le robot s'annonce.

<!-- screenshot: Connexion MQTT, step 4 -->

### 5. Connecter le robot

1. Ouvre l'interface du robot (son adresse `.local` ou son IP), puis **Réglages → Réseau → Home Assistant**.
2. Coche **Activé**, et remplis :
   - **Broker** : l'adresse IP de Home Assistant notée à l'étape 1, par exemple `192.168.1.124`. `homeassistant.local` marche aussi sur la plupart des réseaux, mais l'IP est plus fiable ;
   - **Port** : `1883` ;
   - **Utilisateur** et **Mot de passe** : l'utilisateur de l'étape 3.
3. Clique sur **Enregistrer**. Si un code PIN des réglages est défini, le robot le demande.
4. En quelques secondes, **État** indique **Connecté**. S'il affiche une erreur, voir [Dépannage de la connexion MQTT](#dépannage-de-la-connexion-mqtt).

Le robot se reconnecte tout seul après une coupure de courant ou un redémarrage de Home Assistant.

<!-- screenshot: Connexion MQTT, step 5 -->

### 6. Le retrouver dans Home Assistant

Va dans **Paramètres → Appareils et services → MQTT**, puis **Appareils**. Le robot apparaît sous son nom, avec les [mêmes entités](#3-vérifier-ses-entités), nommées en anglais (Play session, Stow, Speed, Schedule…).

**Après une coupure de courant, ouvre une fois la page du robot** : en MQTT, il ne reçoit l'heure que de ton téléphone. En attendant, la programmation est en pause, et Sessions today et Next Play session sont inconnus.

<details markdown="1">
<summary>Ce qui change par rapport à l'intégration native</summary>

- **Les positions** vont de 0 à 180° ; le robot s'arrête à ses limites de course.
- **Une session de jeu refusée** remet l'interrupteur sur éteint, sans message. L'événement Play session et Infos → Journal, sur le robot, donnent la raison.
- **Firmware** n'a pas de bouton **Installer** : mets à jour depuis la page du robot. L'entité apprend qu'une nouvelle version existe quand quelqu'un ouvre cette page, et l'oublie quand le robot redémarre.

</details>

<!-- screenshot: Connexion MQTT, step 6 -->

## Ajouter ta caméra (facultatif)

Home Assistant peut afficher ta caméra IP à côté des commandes du robot. Il joint la caméra lui-même : le robot ne partage pas ses [réglages de caméra](camera.fr.md).

1. Ajoute la caméra à Home Assistant, si elle n'y est pas encore : **Paramètres → Appareils et services → Ajouter une intégration**, puis soit la marque de ta caméra (Reolink, TP-Link Tapo, ONVIF...), soit **MJPEG IP Camera** pour une adresse MJPEG, soit **Generic camera** (*Caméra générique*) pour une adresse d'image fixe ou un flux RTSP.
2. Note son identifiant d'entité sur la page de l'appareil de l'intégration, par exemple `camera.salon`.
3. Dans le tableau de bord tout prêt ci-dessous, remplace l'exemple `camera.cat_play_area` par celui-ci (étape 5).

## Tableaux de bord tout prêts

Un panneau avec tout : session de jeu, Ranger, programmation, vitesse, positions et ta caméra. Un bouton **Page du robot**, ou un appui long sur la plupart des cartes, ouvre la page du robot lui-même.

1. Va dans **Paramètres → Tableaux de bord → Ajouter un tableau de bord → Nouveau tableau de bord à partir de zéro**, nomme-le, par exemple « Canne à chat », et ouvre-le.
2. Clique sur le crayon (**Modifier le tableau de bord**), puis sur les trois points → **Éditeur de configuration brute**.
3. Remplace tout par le YAML de ta connexion, ci-dessous.
4. Remplace chaque `http://catwandconnect.local/` par l'adresse de ton robot, affichée sur sa page dans **Réglages → Réseau → Wi-Fi**.
5. Remplace `camera.cat_play_area` par [ta caméra](#ajouter-ta-caméra-facultatif), ou supprime cette carte (ses cinq lignes, à partir de `- type: picture-entity`).
6. Clique sur **Enregistrer**.

<details markdown="1">
<summary>Firmware plus ancien, robot renommé, tableau de bord existant</summary>

- **Firmware du robot avant la 0.3.0-beta.3 :** supprime les cartes *Prochaine session de jeu*, *Programmation* et *Sessions automatiques*. Ce firmware n'a pas de programmation.
- **Robot renommé :** les identifiants des entités suivent son nom. Pour « CatWandConnect salon », remplace chaque `catwandconnect_` par `catwandconnect_salon_`. Les identifiants exacts sont sur la page de l'appareil.
- **Tableau de bord existant :** copie seulement les trois sections `- type: grid` dans une de ses vues en sections.
- **Robot ajouté avec l'intégration 0.1.0, avec Home Assistant dans une autre langue que l'anglais :** ses identifiants sont dans cette langue, et les cartes affichent « Entité non disponible ». Supprime le robot dans **Paramètres → Appareils et services → CatWandConnect** et ajoute-le de nouveau.

</details>

### Tableau de bord pour l'intégration native

![Le tableau de bord de l'intégration native : session de jeu, durée et Ranger, la carte joystick, positions et vitesses maximales (avant l'ajout du curseur de vitesse)](../media/screenshots/ha-dashboard-native.png)

<details markdown="1">
<summary>Voir le YAML à copier (intégration native)</summary>

<!-- ha-dashboard-native -->
```yaml
title: Canne à chat
views:
  - title: Canne à chat
    path: catwandconnect
    type: sections
    max_columns: 3
    sections:
      - type: grid
        cards:
          - type: heading
            heading: Session de jeu
            icon: mdi:cat
            badges:
              - type: entity
                entity: sensor.catwandconnect_activity
                show_state: true
              - type: entity
                entity: sensor.catwandconnect_play_session_end
                show_state: true
                visibility:
                  - condition: state
                    entity: sensor.catwandconnect_play_session_end
                    state_not: [unknown, unavailable]
              - type: entity
                entity: update.catwandconnect_firmware
                show_state: true
                visibility:
                  - condition: state
                    entity: update.catwandconnect_firmware
                    state: "on"
              - type: button
                icon: mdi:open-in-new
                text: Page du robot
                tap_action:
                  action: url
                  url_path: http://catwandconnect.local/
          - type: button
            entity: switch.catwandconnect_play_session
            name: Session de jeu
            icon: mdi:play-circle-outline
            show_state: false
            icon_height: 64px
            tap_action:
              action: toggle
            hold_action:
              action: url
              url_path: http://catwandconnect.local/
          - type: tile
            entity: number.catwandconnect_session_duration
            name: Durée de session
            features:
              - type: numeric-input
                style: buttons
            features_position: inline
            hold_action:
              action: url
              url_path: http://catwandconnect.local/
          - type: tile
            entity: button.catwandconnect_stow
            name: Ranger
            color: red
            tap_action:
              action: perform-action
              perform_action: button.press
              target:
                entity_id: button.catwandconnect_stow
            hold_action:
              action: url
              url_path: http://catwandconnect.local/
          - type: tile
            entity: sensor.catwandconnect_next_play_session
            name: Prochaine session de jeu
            hold_action:
              action: url
              url_path: http://catwandconnect.local/
          - type: tile
            entity: switch.catwandconnect_schedule
            name: Programmation
            hold_action:
              action: url
              url_path: http://catwandconnect.local/
          - type: tile
            entity: switch.catwandconnect_automatic_sessions
            name: Sessions automatiques
            hold_action:
              action: url
              url_path: http://catwandconnect.local/
      - type: grid
        cards:
          - type: heading
            heading: Position
            icon: mdi:axis-arrow
          - type: picture-entity
            entity: camera.cat_play_area
            name: Caméra
            camera_view: live
            show_state: false
          - type: custom:catwandconnect-joystick-card
            entity: sensor.catwandconnect_activity
          - type: tile
            entity: number.catwandconnect_speed
            name: Vitesse
            icon: mdi:speedometer-medium
            features:
              - type: numeric-input
                style: slider
            hold_action:
              action: url
              url_path: http://catwandconnect.local/
          - type: tile
            entity: number.catwandconnect_horizontal_position
            name: Horizontal
            features:
              - type: numeric-input
                style: slider
            hold_action:
              action: url
              url_path: http://catwandconnect.local/
          - type: tile
            entity: number.catwandconnect_vertical_position
            name: Vertical
            features:
              - type: numeric-input
                style: slider
            hold_action:
              action: url
              url_path: http://catwandconnect.local/
      - type: grid
        cards:
          - type: heading
            heading: Vitesse maximale
            icon: mdi:speedometer
          - type: tile
            entity: number.catwandconnect_horizontal_maximum_speed
            name: Horizontal
            features:
              - type: numeric-input
                style: buttons
            features_position: inline
            hold_action:
              action: url
              url_path: http://catwandconnect.local/
          - type: tile
            entity: number.catwandconnect_vertical_maximum_speed
            name: Vertical
            features:
              - type: numeric-input
                style: buttons
            features_position: inline
            hold_action:
              action: url
              url_path: http://catwandconnect.local/
```

</details>

La carte joystick est fournie par l'intégration (0.1.1 ou plus récente). Si elle affiche « Custom element doesn't exist », recharge la page (tire vers le bas dans l'appli).

### Tableau de bord pour la connexion MQTT

![Le tableau de bord de la connexion MQTT : session de jeu, durée et Ranger, positions et vitesses maximales (avant l'ajout du curseur de vitesse)](../media/screenshots/ha-dashboard-mqtt.png)

<details markdown="1">
<summary>Voir le YAML à copier (connexion MQTT)</summary>

<!-- ha-dashboard -->
```yaml
title: Canne à chat
views:
  - title: Canne à chat
    path: catwandconnect
    type: sections
    max_columns: 3
    sections:
      - type: grid
        cards:
          - type: heading
            heading: Session de jeu
            icon: mdi:cat
            badges:
              - type: entity
                entity: sensor.catwandconnect_activity
                show_state: true
              - type: entity
                entity: sensor.catwandconnect_play_session_end
                show_state: true
                visibility:
                  - condition: state
                    entity: sensor.catwandconnect_play_session_end
                    state_not: [unknown, unavailable]
              - type: entity
                entity: update.catwandconnect_firmware
                show_state: true
                visibility:
                  - condition: state
                    entity: update.catwandconnect_firmware
                    state: "on"
              - type: button
                icon: mdi:open-in-new
                text: Page du robot
                tap_action:
                  action: url
                  url_path: http://catwandconnect.local/
          - type: button
            entity: switch.catwandconnect_play_session
            name: Session de jeu
            icon: mdi:play-circle-outline
            show_state: false
            icon_height: 64px
            tap_action:
              action: toggle
            hold_action:
              action: url
              url_path: http://catwandconnect.local/
          - type: tile
            entity: number.catwandconnect_session_duration
            name: Durée de session
            features:
              - type: numeric-input
                style: buttons
            features_position: inline
            hold_action:
              action: url
              url_path: http://catwandconnect.local/
          - type: tile
            entity: button.catwandconnect_stow
            name: Ranger
            color: red
            tap_action:
              action: perform-action
              perform_action: button.press
              target:
                entity_id: button.catwandconnect_stow
            hold_action:
              action: url
              url_path: http://catwandconnect.local/
          - type: tile
            entity: sensor.catwandconnect_next_play_session
            name: Prochaine session de jeu
            hold_action:
              action: url
              url_path: http://catwandconnect.local/
          - type: tile
            entity: switch.catwandconnect_schedule
            name: Programmation
            hold_action:
              action: url
              url_path: http://catwandconnect.local/
          - type: tile
            entity: switch.catwandconnect_automatic_sessions
            name: Sessions automatiques
            hold_action:
              action: url
              url_path: http://catwandconnect.local/
      - type: grid
        cards:
          - type: heading
            heading: Position
            icon: mdi:axis-arrow
          - type: picture-entity
            entity: camera.cat_play_area
            name: Caméra
            camera_view: live
            show_state: false
          - type: tile
            entity: number.catwandconnect_speed
            name: Vitesse
            icon: mdi:speedometer-medium
            features:
              - type: numeric-input
                style: slider
            hold_action:
              action: url
              url_path: http://catwandconnect.local/
          - type: tile
            entity: number.catwandconnect_horizontal_position
            name: Horizontal
            features:
              - type: numeric-input
                style: slider
            hold_action:
              action: url
              url_path: http://catwandconnect.local/
          - type: tile
            entity: number.catwandconnect_vertical_position
            name: Vertical
            features:
              - type: numeric-input
                style: slider
            hold_action:
              action: url
              url_path: http://catwandconnect.local/
      - type: grid
        cards:
          - type: heading
            heading: Vitesse maximale
            icon: mdi:speedometer
          - type: tile
            entity: number.catwandconnect_horizontal_maximum_speed
            name: Horizontal
            features:
              - type: numeric-input
                style: buttons
            features_position: inline
            hold_action:
              action: url
              url_path: http://catwandconnect.local/
          - type: tile
            entity: number.catwandconnect_vertical_maximum_speed
            name: Vertical
            features:
              - type: numeric-input
                style: buttons
            features_position: inline
            hold_action:
              action: url
              url_path: http://catwandconnect.local/
```

</details>

## Automatisations

Dans **Paramètres → Automatisations et scènes → Créer une automatisation → Créer une nouvelle automatisation**, trois points → **Modifier en YAML**, colle l'un de ces exemples, puis **Enregistrer**. Ils marchent avec les deux connexions.

Ranger la baguette tous les soirs à 22 h :

```yaml
alias: Ranger la canne à chat le soir
triggers:
  - trigger: time
    at: "22:00:00"
actions:
  - action: button.press
    target:
      entity_id: button.catwandconnect_stow
```

Pour jouer à heures fixes, la programmation du robot lui-même (Réglages → Programmation sur sa page) suffit, sans automatisation. Les automatisations servent aux règles plus fines : seulement quand personne n'est à la maison, pas quand il pleut... Par exemple, lancer une session de jeu de 15 minutes quand tu pars au travail en semaine :

```yaml
alias: Jouer avec le chat après notre départ
triggers:
  - trigger: time
    at: "08:30:00"
conditions:
  - condition: time
    weekday: [mon, tue, wed, thu, fri]
actions:
  - action: number.set_value
    target:
      entity_id: number.catwandconnect_session_duration
    data:
      value: 15
  - action: switch.turn_on
    target:
      entity_id: switch.catwandconnect_play_session
```

Recevoir une notification quand une session de jeu est refusée, avec la raison :

```yaml
alias: Prévenir quand la baguette refuse de jouer
triggers:
  - trigger: state
    entity_id: event.catwandconnect_play_session
conditions:
  - condition: template
    value_template: "{{ trigger.to_state.attributes.event_type == 'refused' }}"
actions:
  - action: notify.notify
    data:
      message: >-
        La baguette a refusé de jouer ({{ trigger.to_state.attributes.reason }}).
```

Avec un robot renommé, adapte les identifiants : `button.catwandconnect_salon_stow` pour « CatWandConnect salon ». Dans tes propres automatisations sur l'événement Session de jeu, déclenche sur tout changement et teste `event_type`, comme ci-dessus : son état n'est que l'heure du dernier événement.

## Dépannage

### Dépannage de l'intégration native

| Problème | À vérifier |
|----------|------------|
| Le robot n'est pas sous *Découverts* | Ajoute-le à la main : **Ajouter une intégration → CatWandConnect**, avec son adresse IP (sur sa page Infos). Si Home Assistant et le robot sont sur des réseaux différents (un Wi-Fi invité ou pour objets connectés), réserve aussi cette adresse dans ta box. Pour découvrir le robot, Home Assistant Container a besoin du réseau en mode hôte, et une machine virtuelle d'une carte réseau en mode pont. Un robot déjà ajouté n'y apparaît plus. |
| *CatWandConnect* n'est pas dans **Ajouter une intégration** | L'intégration n'est pas installée, ou Home Assistant attend un redémarrage ([étape 1](#1-installer-lintégration)) : ouvre **Paramètres → Marketplace** (HACS avant Home Assistant 2026.11) et vérifie qu'elle apparaît comme installée. Recharge ensuite la page du navigateur. |
| *Le firmware de ce robot est trop ancien pour l'intégration* | Le robot a un firmware plus ancien que 0.2.0-beta.2. [Mets-le à jour](install.fr.md#mettre-à-jour-compiler-depuis-les-sources), puis ajoute-le à nouveau. |
| Impossible de joindre le robot | Le robot est allumé, sur le même réseau que Home Assistant, et son interface s'ouvre dans un navigateur à l'adresse que tu as saisie. |
| Home Assistant redemande le code PIN | Le code PIN des réglages du robot a changé. Clique sur **Reconfigurer** et saisis le code PIN actuel. |
| Entités indisponibles | Le robot est éteint ou hors Wi-Fi. Elles reviennent toutes seules dans les 30 secondes environ qui suivent sa reconnexion. Si elles restent indisponibles, vérifie que l'interface du robot s'ouvre ; si son IP a changé et que la découverte ne le voit pas (autre VLAN), réserve son adresse dans ta box. |
| La session de jeu ne démarre pas | Home Assistant dit pourquoi : le robot n'est pas encore calibré, ou il est en train de se ranger, de se calibrer ou de régler une vitesse. Calibre-le depuis son écran principal. |

Pour un rapport de bug, ajoute les diagnostics de l'intégration : sur la page de l'appareil du robot, les trois points → **Télécharger les diagnostics**. Le nom de ton Wi-Fi, tes adresses et les détails du broker y sont masqués, comme dans le rapport de diagnostic.

### Dépannage de la connexion MQTT

| État dans les Réglages du robot | À vérifier |
|---------------------------------|------------|
| Broker injoignable | L'adresse du broker et le port `1883`, et que l'application Mosquitto broker est démarrée ([étape 2](#2-installer-le-broker-mqtt)). Mets l'IP de Home Assistant au lieu de `homeassistant.local`. |
| Le broker a refusé l'utilisateur ou le mot de passe | L'utilisateur et le mot de passe de l'[étape 3](#3-créer-un-utilisateur-pour-le-robot). Retape le mot de passe dans le robot (il n'affiche jamais celui enregistré). Le nom d'utilisateur ne peut pas être `homeassistant` ni `addons`. |
| Connecté, mais aucun appareil dans Home Assistant | L'intégration MQTT est installée ([étape 4](#4-ajouter-lintégration-mqtt)), avec la découverte activée et le préfixe `homeassistant`. |
| Entités indisponibles | Le robot est éteint ou hors Wi-Fi. Elles reviennent dans la minute qui suit sa reconnexion. |
| L'interrupteur de session de jeu revient sur éteint | Le robot n'est pas encore calibré, ou il est en train de se ranger, de se calibrer ou de régler une vitesse. Calibre-le depuis son écran principal. |

Les topics MQTT du robot sont documentés dans l'[API du robot](api.fr.md#home-assistant-mqtt).

### Toujours bloqué ?

Voir [Obtenir de l'aide](../SUPPORT.fr.md), ou ouvre **Aide** dans Réglages → Robot. Les bugs de l'intégration native se signalent dans [son propre dépôt](https://github.com/vistorx/ha-catwandconnect/issues/new/choose) ; ceux de la connexion MQTT, dans les [issues de CatWandConnect](https://github.com/vistorx/CatWandConnect/issues/new/choose).

Ensuite : joue ! Toutes les fonctionnalités sont décrites dans [Fonctionnalités](features.fr.md).
