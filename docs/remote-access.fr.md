# Accès à distance

L'accès à distance ouvre la page du robot quand tu n'es pas chez toi : vérifie qu'il va bien, lance une session de jeu ou range-le depuis le travail ou en vacances. Il est facultatif et désactivé tant que tu ne l'actives pas.

Le robot rejoint un réseau privé pour tes propres appareils, géré par un service que tu choisis, [Tailscale](https://tailscale.com/) ou [NetBird](https://netbird.io/), ou par ton propre serveur [WireGuard](https://www.wireguard.com/). Le robot rejoint ton réseau comme un appareil à part entière, et ton téléphone le rejoint avec l'application du service. Seuls tes appareils peuvent joindre le robot ; rien n'est ouvert sur ta box (sauf pour ton propre serveur, si tu en as un) et aucun service CatWandConnect ne passe au milieu.

## Quel service ?

Choisis-en un ; tu pourras changer plus tard avec une clé de l'autre.

| | Tailscale | NetBird | WireGuard |
|---|---|---|---|
| Compte | Gratuit pour un usage personnel, ou ton propre serveur [Headscale](https://headscale.net/) (open source) | Offre gratuite de NetBird cloud, ou ton propre serveur NetBird (open source) | Aucun : un serveur WireGuard que tu as déjà |
| Chemin | En direct quand c'est possible, sinon via les relais de Tailscale | Toujours via ton relais NetBird | Toujours via ton serveur |
| Appareils que le robot connaît | Jusqu'à 32 | Jusqu'à 8 | Tous ceux que ton serveur laisse passer |
| Caméra par l'accès à distance | Oui, relayée par le robot | Oui, relayée par le robot | Oui, relayée par le robot |
| Clé | Clé d'authentification, `tskey-auth-…` | Clé de configuration, comme `A616097E-FCF0-48FA-9354-CA4A61142761` | Une configuration client, `[Interface]` … `[Peer]` … |
| Port à ouvrir sur une box | Aucun | Aucun (NetBird cloud) | Le port UDP de ton serveur |

Tu hésites ? Prends Tailscale : c'est le plus simple. Prends NetBird si tu l'utilises déjà. Les deux te laissent héberger ton propre serveur : Headscale pour Tailscale, celui de NetBird pour NetBird. Prends WireGuard seulement si tu as déjà un serveur WireGuard, sur ta box ou ailleurs.

## Ce qu'il te faut

| Quoi | Remarques |
|------|-------|
| Une carte avec PSRAM | Une ESP32-S3 avec 8 Mo de PSRAM, comme l'ESP32-S3-DevKitC-1 **N16R8** ou **N8R8** (le **R8** du nom, c'est la PSRAM). L'accès à distance a besoin de cette mémoire en plus, avec tous les services : sur une carte sans PSRAM, il reste désactivé et la configuration n'est pas proposée. Voir [Quelle carte ?](bom.md#quelle-carte-). |
| Un téléphone ou un ordinateur sur le Wi-Fi du robot | Pour la configuration, une dizaine de minutes. |
| Un compte Tailscale ou NetBird, ou un serveur WireGuard | La configuration crée le compte avec toi, pas le serveur. |
| L'application du service sur ton téléphone | La configuration te donne les liens vers l'App Store et Google Play. |

## Le configurer

Sur la page du robot, ouvre **Réglages → Réseau → Accès à distance** et touche **Configurer l'accès à distance**. La configuration te guide en sept étapes ; **Retour** revient à l'étape précédente et **Annuler** la quitte à tout moment.

### 1. Choisis un service

Choisis **Tailscale**, **NetBird** ou **WireGuard** (voir [Quel service ?](#quel-service-)) et touche **Suivant**. Les étapes suivantes sont pour ce service.

<!-- screenshot: step 1 -->

### Avec Tailscale

#### 2. Crée un compte Tailscale gratuit

Touche **Créer un compte Tailscale** et inscris-toi avec un compte Google, Microsoft, Apple ou GitHub. Tu en as déjà un ? Touche **Suivant**.

<!-- screenshot: step 2 -->

#### 3. Crée une clé d'authentification

Touche **Ouvrir la page des clés Tailscale**, puis suis la liste à l'écran : **Generate auth key**, laisse **Reusable** et **Ephemeral** désactivés, active **Pre-approved** s'il apparaît, choisis l'expiration la plus longue possible (90 jours au maximum), puis **Generate key** et copie la clé. Elle commence par `tskey-auth-`.

<!-- screenshot: step 3 -->

#### 4. Colle la clé

Colle la clé et touche **Connecter** (saisis le code PIN des réglages s'il y en a un). Une clé incorrecte est refusée tout de suite, avec ce qui ne va pas.

<!-- screenshot: step 4 -->

#### 5. Attends que le robot rejoigne ton réseau

Le robot rejoint ton tailnet, en général en quelques secondes, une minute au plus. L'étape indique comment il est connecté, ou que faire s'il ne se connecte pas (voir [S'il ne se connecte pas](#sil-ne-se-connecte-pas)).

Si elle affiche la date d'expiration de la clé du robot, touche **Ouvrir la page Machines**, trouve le robot (nommé comme son adresse `.local`, par exemple `catwandconnect-3f9a`), ouvre son menu **⋯** et choisis **Disable key expiry**. Sinon le robot quitte ton tailnet à cette date.

<!-- screenshot: step 5 -->

!!! note "En direct ou via un relais"
    *Connecté (direct)* veut dire que tes appareils joignent le robot directement par internet. *Connecté (via un relais)* veut dire que ça passe par un des relais de Tailscale, ce qui marche partout mais un peu plus lentement. Dans les deux cas, c'est chiffré de bout en bout.

#### 6. Installe Tailscale sur ton téléphone

Installe l'application depuis l'**App Store** ou **Google Play**, ouvre-la et connecte-toi avec le même compte qu'à l'étape 2.

<!-- screenshot: step 6 -->

#### 7. L'adresse à distance de ton robot

La dernière étape affiche l'adresse à distance du robot, par exemple `http://100.101.102.103/`, avec son QR code : scanne-le avec l'appareil photo de ton téléphone, ou touche **Ouvrir cette adresse**. Ouverte depuis cette adresse, l'étape te propose d'ajouter la page à ton écran d'accueil.

<!-- screenshot: step 7 -->

Quand tu n'es pas chez toi, active l'application Tailscale et ouvre l'adresse. Une fois l'accès à distance activé, **Réglages → Réseau → Accès à distance** propose **Afficher l'adresse à distance et son QR code** pour les retrouver.

### Avec Tailscale et ton propre serveur Headscale

[Headscale](https://headscale.net/) remplace le serveur de coordination de Tailscale par un serveur à toi ; le robot et ton téléphone gardent le client Tailscale. Suis les étapes de Tailscale, avec ces différences :

- **Étape 2 :** pas de compte Tailscale ; touche **Suivant**.
- **Étape 3 :** crée la clé sur ton serveur, pour l'utilisateur de ton téléphone : `headscale preauthkeys create --user <utilisateur>`. Elle commence par `hskey-auth-` (48 caractères sans ce début avant Headscale 0.28).
- **Étape 4 :** ouvre **Ton propre serveur Headscale** et saisis son adresse, par exemple `https://headscale.example.com` (avec son port si ce n'est pas 443), puis colle la clé.
- **Étape 5 :** si l'étape affiche une date d'expiration de la clé, désactive-la sur ton serveur plutôt que sur la page Machines.
- **Étape 6 :** dans l'application Tailscale, indique l'adresse de ton serveur avant de te connecter : dans le menu des comptes, choisis le serveur de coordination alternatif (ou personnalisé).

Ton serveur doit avoir une adresse en `https://` avec un certificat d'une autorité publique, comme Let's Encrypt : le robot refuse `http://`, un certificat auto-signé et une adresse avec un chemin. Le nom du serveur fait 63 caractères au maximum. Quand un serveur à toi est réglé, le robot ne se connecte jamais à celui de Tailscale : si le tien ne répond pas, il continue d'essayer et te le dit.

!!! note "Pas encore testé sur un vrai serveur"
    La connexion du robot à un serveur Headscale n'a pas encore été essayée sur un vrai serveur. Dis-nous comment ça se passe.

### Avec NetBird

#### 2. Crée un compte NetBird gratuit

Touche **Créer un compte NetBird** et inscris-toi sur NetBird cloud. Tu as déjà un compte, ou ton propre serveur NetBird ? Touche **Suivant**.

#### 3. Crée une clé de configuration

Touche **Ouvrir la page des clés de configuration NetBird** (avec ton propre serveur, ouvre plutôt son tableau de bord), puis suis la liste à l'écran : **Create Setup Key**, donne-lui un nom, garde-la à usage unique (pas réutilisable), laisse **Ephemeral Peers** désactivé, puis **Create Setup Key** et copie la clé. N'importe quelle expiration convient : NetBird ne la demande qu'à la première connexion du robot.

#### 4. Colle la clé

Colle la clé de configuration. Avec ton propre serveur NetBird, saisis aussi son URL de gestion, par exemple `https://netbird.example.com` (avec son port s'il en a un) ; laisse le champ vide avec NetBird cloud. Touche **Connecter** (saisis le code PIN des réglages s'il y en a un). Une clé ou une URL incorrecte est refusée tout de suite.

#### 5. Attends que le robot rejoigne ton réseau

Le robot rejoint ton réseau NetBird, en général en quelques secondes, une minute au plus, et apparaît dans les **Peers** du tableau de bord sous son nom (par exemple `catwandconnect-3f9a`). Il indique toujours *Connecté (via un relais)* : avec NetBird, tout passe par ton relais NetBird. Une clé de configuration ne sert qu'une fois : ensuite, le robot se connecte avec sa propre clé d'appareil, qui n'expire pas.

#### 6. Installe NetBird sur ton téléphone

Installe l'application NetBird depuis l'**App Store** ou **Google Play**, ouvre-la et connecte-toi avec le même compte qu'à l'étape 2 (avec ton propre serveur, indique d'abord son adresse dans l'application).

#### 7. L'adresse à distance de ton robot

Comme avec Tailscale, la dernière étape affiche l'adresse à distance du robot et son QR code. Quand tu n'es pas chez toi, active NetBird dans l'application et ouvre l'adresse.

Si ton réseau NetBird a des règles d'accès, autorise ton téléphone à joindre le robot (port TCP 80, ou tout).

### Avec ton propre serveur WireGuard

Le robot se connecte à un serveur WireGuard que tu as déjà (une box, un serveur à la maison, un serveur loué), et ton téléphone joint le robot en passant par ce serveur.

#### 2 et 3. Crée la configuration du robot

Sur ton serveur, ajoute un client (un *peer*) pour le robot, comme tu le fais pour un téléphone :

- **Un rien que pour le robot.** Deux appareils avec la même configuration se coupent l'un l'autre.
- **`Address`** : une adresse IPv4, libre sur le réseau du tunnel, comme `10.8.0.5/24`. Ce réseau ne doit pas être celui de ta maison.
- **`AllowedIPs`** : le réseau du tunnel, comme `10.8.0.0/24`.
- **`Endpoint`** : le nom ou l'adresse IPv4 de ton serveur et son port UDP, ouvert sur internet.
- **Les clients doivent pouvoir se joindre entre eux** sur le serveur, sinon ton téléphone n'atteindra pas le robot.

Elle ressemble à ça :

```ini
[Interface]
PrivateKey = (la clé privée du robot)
Address = 10.8.0.5/24

[Peer]
PublicKey = (la clé publique de ton serveur)
PresharedKey = (facultatif)
AllowedIPs = 10.8.0.0/24
Endpoint = vpn.example.com:51820
```

`ListenPort`, `MTU` et `PersistentKeepalive` sont facultatifs. `DNS` et les lignes propres à `wg-quick` sont ignorées.

#### 4. Colle la configuration

Colle tout le texte et touche **Connecter** (tape le code PIN des réglages s'il y en a un). Une erreur est refusée tout de suite, avec ce qui ne va pas. Le robot n'affiche plus jamais la configuration.

#### 5. Attends la réponse de ton serveur

*Connecté à ton serveur* veut dire que le serveur a vraiment répondu (un échange de clés WireGuard). S'il ne répond pas en une minute et demie, l'état passe à *Erreur, nouvel essai en cours* avec ce qu'il faut vérifier, et le robot continue d'essayer.

#### 6 et 7. Ton téléphone, et l'adresse du robot

Installe l'application WireGuard, ajoute une **autre** configuration créée sur ton serveur pour le téléphone, et active-la quand tu n'es pas chez toi. L'adresse à distance du robot est l'`Address` de sa configuration, comme `http://10.8.0.5/`.

#### Ce qui passe par le tunnel

Le robot reste joignable chez toi, quoi que dise la configuration :

- **Seules les `AllowedIPs` passent par le tunnel.** Le reste du trafic du robot (Home Assistant, mises à jour, caméra) n'y passe jamais. Les appareils des `AllowedIPs` peuvent ouvrir la page du robot ; le robot, lui, n'appelle que des appareils du réseau du tunnel.
- **`0.0.0.0/0` (tout) compte comme le réseau du tunnel**, ici `10.8.0.0/24`. Si `Address` finit par `/32`, ce réseau n'est pas connu et la configuration est refusée : écris le réseau dans `AllowedIPs`.
- **Les plages qui recouvrent ton réseau à la maison sont laissées de côté**, et la page te le dit. Si le tunnel lui-même utilise les adresses de ton réseau à la maison, le robot ne l'ouvre pas : donne une autre plage au tunnel sur ton serveur.
- **Le tunnel s'arrête au robot.** Il ne donne pas accès aux autres appareils de ton réseau à la maison.

Limites : un seul serveur, une seule adresse IPv4, 8 plages au plus dans `AllowedIPs`, pas d'IPv6 (ni dans le tunnel, ni pour joindre le serveur).

!!! note "Pas encore testé sur un vrai serveur"
    La connexion WireGuard du robot n'a pas encore été essayée avec un vrai robot et un vrai serveur. Dis-nous comment ça se passe.

## Si la clé expire

Tailscale seulement : une configuration WireGuard n'expire pas, la clé de configuration NetBird ne sert qu'une fois, et la clé d'appareil NetBird du robot n'expire pas.

Deux semaines avant l'expiration de la clé du robot, l'écran principal affiche un bandeau avec la date. **Que faire** ouvre l'étape où tu désactives son expiration. Si la clé a expiré, le bandeau le dit et **Nouvelle clé** ouvre l'étape de la clé : crée une nouvelle clé et colle-la. **×** masque le bandeau pour une journée. Il n'y a pas de bandeau quand l'accès à distance est désactivé ou que la clé n'expire jamais.

<!-- screenshot: banner -->

## Changer de service ou de clé

Refais la configuration et choisis un autre service, ou colle une nouvelle clé ou configuration : le robot quitte le réseau où il était, puis se connecte avec la nouvelle clé. Avec NetBird, le robot redémarre tout seul pour lancer la nouvelle connexion (*Redémarrage du robot…*), puis se connecte : environ 20 secondes. Supprime aussi le robot de la console d'administration ou du tableau de bord de l'ancien réseau.

## Le désactiver

Dans **Réglages → Réseau → Accès à distance**, décoche **Activé** et appuie sur **Enregistrer**. Le robot quitte ton réseau tout de suite et oublie sa clé et ses clés d'appareil. Supprime aussi le robot dans la console d'administration Tailscale, le tableau de bord NetBird ou ton serveur WireGuard. Pour réutiliser l'accès à distance, refais les étapes avec une nouvelle clé ou configuration.

## Bon à savoir

- **Une mise à jour du firmware à distance demande deux confirmations.** Si la mise à jour se passe mal, personne ne sera peut-être près du robot pour le rallumer. Tu peux quand même mettre à jour ; la page te demande de confirmer une deuxième fois.
- **La clé reste sur le robot.** La clé, ou la configuration WireGuard, est enregistrée dans la mémoire flash du robot comme ton mot de passe Wi-Fi, et n'est plus jamais affichée, ni dans le log du robot, ni dans le rapport de diagnostic. Le rapport masque aussi l'adresse et le nom du robot sur ton réseau privé, et l'adresse de ton propre serveur.
- **La caméra marche aussi.** Quand le robot relaie l'image de la caméra (une carte avec PSRAM et une caméra en `http://`, voir [Caméra](camera.fr.md#via-le-robot-ou-directement-depuis-la-caméra)), l'écran principal l'affiche loin de chez toi comme à la maison : le robot va la chercher sur la caméra, sur ton réseau à la maison. Ton téléphone n'a besoin de rien d'autre que l'application du service.
- **Le QR code est fabriqué dans la page.** Aucun service extérieur ne voit l'adresse du robot.
- **À quoi le robot se connecte.** Quand l'accès à distance est activé, et seulement à ce moment-là, le robot se connecte aux serveurs de ton service pour trouver tes appareils, et à tes appareils : avec Tailscale, son serveur de coordination (ou ton serveur Headscale), les relais qu'il annonce (ceux de Tailscale, sauf si ton serveur a les siens), et les serveurs de découverte d'adresse (STUN) de Tailscale et de Google, qui donnent au robot son adresse publique ; avec NetBird, ses serveurs de gestion, de signal et de relais (ceux de NetBird cloud ou les tiens), et un serveur de temps sur internet (`pool.ntp.org`) quand le robot ne connaît pas encore l'heure, dont NetBird a besoin pour son chiffrement ; avec WireGuard, ton serveur seulement, une recherche de son nom pour le trouver, et le même serveur de temps quand le robot ne connaît pas l'heure, dont WireGuard a besoin aussi. Quand il est désactivé, il ne se connecte à rien en dehors de chez toi ([ADR 0015](adr/0015-the-robot-connects-to-the-owners-remote-access-provider.md)).
- **Jusqu'à 32 appareils avec Tailscale, 8 avec NetBird.** Le robot garde l'adresse de ce nombre d'appareils de ton réseau au plus. Au-delà, utilise les règles d'accès ([Tailscale](https://tailscale.com/kb/1018/acls), [NetBird](https://docs.netbird.io/manage/access-control)) pour que seul ton téléphone puisse joindre le robot : le robot ne reçoit alors que les appareils qui ont le droit de le joindre.
- **NetBird passe toujours par son relais.** Le client NetBird du robot ne fait pas de connexion directe, donc la page est un peu plus lente que par un chemin direct Tailscale.

## S'il ne se connecte pas

| État | Que faire |
|------|-------|
| *Connexion…* pendant plus de 2 minutes | Vérifie que le Wi-Fi du robot a accès à internet. Certains réseaux invités ou d'école bloquent Tailscale ou NetBird. Avec ton propre serveur, vérifie son adresse : la page te le dit quand un serveur Headscale est injoignable. |
| *Clé expirée : colle une nouvelle clé* | La clé a déjà servi, a expiré ou a été révoquée (avec NetBird, aussi : le robot a été retiré de ton réseau). Touche **Créer une nouvelle clé** et colle la nouvelle. |
| *Redémarrage du robot…* | Normal après un changement de clé NetBird ou de service : le robot redémarre, puis se connecte. Si ça dure, recharge la page au bout d'une minute. |
| *Erreur, nouvel essai en cours* avec WireGuard | La page dit pourquoi. Ton serveur ne répond pas : vérifie qu'il tourne, que son port UDP est ouvert, que les clés correspondent des deux côtés et qu'aucun autre appareil n'utilise la configuration du robot. |
| *Erreur, nouvel essai en cours* | Le robot réessaie toutes les 30 secondes. Si ça dure, [ouvre une issue](https://github.com/vistorx/CatWandConnect/issues/new/choose) avec le rapport de diagnostic de la page Infos. |
| *Demande une carte avec PSRAM* | Ta carte n'a pas de PSRAM, donc l'accès à distance reste désactivé. Il lui faut une ESP32-S3 avec PSRAM : voir [Quelle carte ?](bom.md#quelle-carte-). |
