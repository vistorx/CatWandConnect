# Accès à distance

Ouvre la page du robot quand tu n'es pas chez toi : lance une session de jeu, regarde la caméra ou range la baguette depuis le travail ou en vacances. C'est facultatif, désactivé tant que tu ne l'actives pas, et ça se configure en une dizaine de minutes.

Le robot et ton téléphone rejoignent le même réseau privé, géré par un service que tu choisis. Seuls tes appareils peuvent joindre le robot, et aucun service CatWandConnect ne passe au milieu.

## Quel service ?

**Tu hésites ? Prends Tailscale.** Tu pourras changer plus tard.

| Service | Prends-le si | Bon à savoir |
|---|---|---|
| [Tailscale](#avec-tailscale) | Tu veux le plus simple | Compte gratuit pour un usage personnel. Connexion directe quand c'est possible, jusqu'à 32 appareils. |
| [NetBird](#avec-netbird) | Tu utilises déjà NetBird, ou tu veux tout héberger toi-même | Compte gratuit, ou ton propre serveur NetBird. Toujours via son relais, un peu plus lent, jusqu'à 8 appareils. |
| [WireGuard](#avec-ton-propre-serveur-wireguard) | Tu as déjà un serveur WireGuard | Pas de compte, mais tu crées les configurations et tu ouvres le port UDP du serveur. |
| [Headscale](#avec-tailscale-et-ton-propre-serveur-headscale) | Tu as déjà un serveur Headscale | Comme Tailscale, sans compte Tailscale. |

<details markdown="1">
<summary>Ce qui a été testé sur un vrai robot</summary>

- **Tailscale :** testé, y compris depuis un téléphone loin de la maison.
- **NetBird :** le robot se connecte ; ouvrir sa page depuis un téléphone n'a pas encore été testé.
- **WireGuard :** testé face à un pair WireGuard de test, pas encore avec un vrai serveur (une box ou un serveur à la maison).
- **Headscale :** pas encore testé.

Tu as essayé l'un des trois derniers ? [Raconte-nous](../SUPPORT.fr.md).

</details>

## Ce qu'il te faut

| Quoi | Remarques |
|------|-------|
| Une carte avec PSRAM | Une ESP32-S3 avec 8 Mo de PSRAM, comme l'ESP32-S3-DevKitC-1 **N16R8** ou **N8R8**. Elle ne rentre pas encore dans le corps du Mk3. Sur les autres cartes, l'accès à distance reste désactivé. Voir [Quelle carte ?](bom.fr.md#quelle-carte-). |
| Un téléphone ou un ordinateur sur le Wi-Fi du robot | Pour la configuration. |
| Ton téléphone | La configuration te donne le lien vers l'application du service. |

## Le configurer

Sur la page du robot, ouvre **Réglages → Réseau → Accès à distance** et touche **Configurer l'accès à distance**. Le robot te guide en sept étapes.

### 1. Choisis un service

Choisis **Tailscale**, **NetBird** ou **WireGuard** et touche **Suivant**. Pour Headscale, choisis **Tailscale**.

<!-- screenshot: step 1 -->

Suis ensuite la partie de ton service :

- [Avec Tailscale](#avec-tailscale)
- [Avec Tailscale et ton propre serveur Headscale](#avec-tailscale-et-ton-propre-serveur-headscale)
- [Avec NetBird](#avec-netbird)
- [Avec ton propre serveur WireGuard](#avec-ton-propre-serveur-wireguard)

### Avec Tailscale

#### 2. Crée un compte Tailscale gratuit

Touche **Créer un compte Tailscale** et inscris-toi. Tu en as déjà un ? Touche **Suivant**.

<!-- screenshot: step 2 -->

#### 3. Crée une clé d'authentification

Touche **Ouvrir la page des clés Tailscale**, puis :

1. Touche **Generate auth key**.
2. Laisse **Reusable** et **Ephemeral** désactivés. Active **Pre-approved** s'il apparaît.
3. Choisis l'expiration la plus longue possible (90 jours au maximum).
4. Touche **Generate key** et copie la clé. Elle commence par `tskey-auth-`.

<!-- screenshot: step 3 -->

#### 4. Colle la clé

Colle la clé et touche **Connecter**.

<!-- screenshot: step 4 -->

#### 5. Attends que le robot rejoigne ton réseau

Ça prend quelques secondes, une minute au plus. *Connecté (direct)* et *Connecté (via un relais)* conviennent tous les deux, et tout est chiffré ; un relais est juste un peu plus lent.

Si l'étape affiche une date d'expiration de la clé, désactive-la, sinon le robot quittera ton réseau à cette date : touche **Ouvrir la page Machines**, trouve le robot (par exemple `catwandconnect-3f9a`), ouvre son menu **⋯** et choisis **Disable key expiry**.

<!-- screenshot: step 5 -->

#### 6. Installe Tailscale sur ton téléphone

Installe l'application depuis l'**App Store** ou **Google Play** et connecte-toi avec le même compte.

<!-- screenshot: step 6 -->

#### 7. L'adresse à distance de ton robot

Scanne le QR code avec ton téléphone, ou touche **Ouvrir cette adresse**. La page te propose ensuite de l'ajouter à ton écran d'accueil.

<!-- screenshot: step 7 -->

Quand tu n'es pas chez toi, active l'application Tailscale et ouvre cette adresse. Pour la retrouver : **Réglages → Réseau → Accès à distance → Afficher l'adresse à distance et son QR code**.

### Avec Tailscale et ton propre serveur Headscale

[Headscale](https://headscale.net/) est un serveur open source qui remplace celui de Tailscale. Pas encore testé sur un vrai serveur.

<details markdown="1">
<summary>Voir les étapes pour Headscale</summary>

Ton serveur doit avoir une adresse en `https://` avec un certificat d'une autorité publique, comme Let's Encrypt. Le robot refuse `http://`, un certificat auto-signé, une adresse avec un chemin ou un nom de serveur de plus de 63 caractères.

Suis les [étapes de Tailscale](#avec-tailscale), avec ces différences :

- **Étape 2 :** pas de compte à créer ; touche **Suivant**.
- **Étape 3 :** crée la clé sur ton serveur, pour l'utilisateur de ton téléphone : `headscale preauthkeys create --user <utilisateur>`. Elle commence par `hskey-auth-` (avant Headscale 0.28 : 48 caractères, sans ce début).
- **Étape 4 :** ouvre **Ton propre serveur Headscale** et saisis son adresse, par exemple `https://headscale.example.com` (ajoute le port si ce n'est pas 443), puis colle la clé.
- **Étape 5 :** si une date d'expiration s'affiche, désactive-la sur ton serveur.
- **Étape 6 :** avant de te connecter, ouvre le menu des comptes de l'application, choisis le serveur de coordination alternatif (ou personnalisé) et saisis l'adresse du tien.

Le robot ne se connecte alors jamais au serveur de Tailscale, même quand le tien ne répond pas.

</details>

### Avec NetBird

[NetBird](https://netbird.io/) est open source : utilise NetBird cloud, ou ton propre serveur NetBird.

<details markdown="1">
<summary>Voir les étapes pour NetBird</summary>

#### 2. Crée un compte NetBird gratuit

Touche **Créer un compte NetBird** et inscris-toi. Tu as déjà un compte, ou ton propre serveur ? Touche **Suivant**.

#### 3. Crée une clé de configuration

Touche **Ouvrir la page des clés de configuration NetBird** (avec ton propre serveur, ouvre plutôt son tableau de bord), puis :

1. Touche **Create Setup Key** et donne-lui un nom.
2. Garde-la à usage unique (pas réutilisable) et laisse **Ephemeral Peers** désactivé. N'importe quelle expiration convient : la clé ne sert qu'une fois.
3. Touche **Create Setup Key** et copie la clé. Elle ressemble à `A616097E-FCF0-48FA-9354-CA4A61142761`.

#### 4. Colle la clé de configuration

Colle la clé et touche **Connecter**. Avec ton propre serveur, saisis d'abord son URL de gestion, par exemple `https://netbird.example.com` ; avec NetBird cloud, laisse ce champ vide.

#### 5. Attends que le robot rejoigne ton réseau

Ça prend quelques secondes, une minute au plus. L'état est toujours *Connecté (via un relais)* : avec NetBird, le robot ne fait pas de connexion directe.

#### 6. Installe NetBird sur ton téléphone

Installe l'application depuis l'**App Store** ou **Google Play** et connecte-toi avec le même compte (avec ton propre serveur, indique d'abord son adresse dans l'application).

Si ton réseau a des règles d'accès, autorise ton téléphone à joindre le robot sur le port TCP 80.

#### 7. L'adresse à distance de ton robot

Scanne le QR code avec ton téléphone. Quand tu n'es pas chez toi, active NetBird et ouvre cette adresse.

</details>

### Avec ton propre serveur WireGuard

Le robot et ton téléphone se connectent tous les deux à un serveur [WireGuard](https://www.wireguard.com/) que tu as déjà : une box, un serveur à la maison ou un serveur loué. Pas encore de serveur ? Tailscale est bien plus simple.

<details markdown="1">
<summary>Voir les étapes pour WireGuard</summary>

#### 2 et 3. Crée la configuration du robot

Sur ton serveur, ajoute un client (un *peer*) **rien que pour le robot**, comme tu le fais pour un téléphone :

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

- **`Address`** : une adresse IPv4 libre sur le réseau du tunnel, qui ne doit pas être celui de ta maison.
- **`AllowedIPs`** : le réseau du tunnel.
- **`Endpoint`** : le nom ou l'adresse IPv4 de ton serveur, et son port UDP, ouvert sur internet.
- **Sur le serveur**, autorise les clients à se joindre entre eux, sinon ton téléphone n'atteindra pas le robot.

#### 4. Colle la configuration

Colle tout le texte et touche **Connecter**. S'il y a une erreur, la page te dit laquelle.

#### 5. Attends la réponse de ton serveur

*Connecté à ton serveur* veut dire qu'il a vraiment répondu. Après une minute et demie sans réponse, la page te dit quoi vérifier, et le robot continue d'essayer.

#### 6 et 7. Ton téléphone, et l'adresse du robot

Installe l'application WireGuard et ajoute une **autre** configuration, créée sur ton serveur pour le téléphone. Quand tu n'es pas chez toi, active-la et ouvre l'`Address` du robot, par exemple `http://10.8.0.5/`.

#### Ce qui passe par le tunnel

Le robot reste joignable chez toi, quoi que dise la configuration :

- **Seules les `AllowedIPs` passent par le tunnel**, pas le reste du trafic du robot (Home Assistant, la caméra). Les appareils de ces plages peuvent ouvrir la page du robot ; le robot, lui, n'appelle que des appareils du réseau du tunnel.
- **Le tunnel s'arrête au robot.** Il ne donne pas accès aux autres appareils de ta maison.
- **`0.0.0.0/0` compte comme le réseau du tunnel**, ici `10.8.0.0/24`. Si `Address` finit par `/32`, c'est refusé : écris le réseau dans `AllowedIPs`.
- **Les plages qui recouvrent ton réseau à la maison sont laissées de côté**, et la page te le dit. Si le tunnel lui-même utilise les adresses de ton réseau à la maison, le robot ne l'ouvre pas.

Limites : un seul serveur, une seule adresse IPv4, 8 plages au plus dans `AllowedIPs`, pas d'IPv6. `ListenPort`, `MTU` et `PersistentKeepalive` sont facultatifs ; `DNS` et les lignes propres à `wg-quick` sont ignorées.

</details>

## Si la clé expire

Seulement avec Tailscale ou Headscale, si tu as laissé l'expiration de la clé active. Deux semaines avant la date, l'écran principal affiche un bandeau :

- **Que faire** ouvre l'étape qui désactive l'expiration.
- **Nouvelle clé** (une fois la clé expirée) ouvre l'étape pour en créer une et la coller.

<!-- screenshot: banner -->

## Changer de service ou de clé

Refais la configuration. Avec NetBird, le robot peut d'abord redémarrer tout seul (environ 20 secondes). Supprime ensuite l'ancien robot du service que tu quittes.

## Le désactiver

Dans **Réglages → Réseau → Accès à distance**, décoche **Activé** et touche **Enregistrer**. Le robot quitte le réseau et oublie sa clé. Supprime-le aussi de la console de ton service ou de ton serveur.

## Bon à savoir

- **La caméra marche aussi**, quand le robot relaie son image : voir [Caméra](camera.fr.md#via-le-robot-ou-directement-depuis-la-caméra).
- **La clé reste sur le robot**, comme ton mot de passe Wi-Fi : elle n'est plus jamais affichée, ni dans le log, ni dans le rapport de diagnostic.
- **Une mise à jour du firmware à distance demande deux confirmations** : si elle se passe mal, il n'y aura peut-être personne près du robot.

<details markdown="1">
<summary>Plus de 32 appareils (Tailscale) ou de 8 (NetBird)</summary>

Le robot ne garde que ce nombre d'appareils de ton réseau. Au-delà, utilise les règles d'accès ([Tailscale](https://tailscale.com/kb/1018/acls), [NetBird](https://docs.netbird.io/manage/access-control)) pour que seul ton téléphone puisse joindre le robot : il ne reçoit alors que celui-là.

</details>

<details markdown="1">
<summary>À quoi le robot se connecte sur internet</summary>

À rien tant que l'accès à distance est désactivé. Quand il est activé ([ADR 0015](adr/0015-the-robot-connects-to-the-owners-remote-access-provider.md), en anglais) :

- **Tailscale :** son serveur de coordination (ou ton serveur Headscale), les relais que ce serveur annonce, et les serveurs STUN de Tailscale et de Google, qui donnent au robot son adresse publique.
- **NetBird :** ses serveurs de gestion, de signal et de relais (ceux de NetBird cloud ou les tiens), et un serveur de temps (`pool.ntp.org`) quand le robot n'a pas l'heure.
- **WireGuard :** ton serveur, une recherche de son nom pour le trouver, et le même serveur de temps quand le robot n'a pas l'heure.

Le QR code est fabriqué dans la page : aucun service extérieur ne voit l'adresse du robot.

</details>

## S'il ne se connecte pas

| État | Que faire |
|------|-------|
| *Connexion…* pendant plus de 2 minutes | Vérifie que le Wi-Fi du robot a accès à internet : certains réseaux invités ou d'école bloquent ces services. Avec ton propre serveur, vérifie son adresse. |
| *Clé expirée : colle une nouvelle clé* | La clé a déjà servi, a expiré ou a été révoquée, ou le robot a été retiré de ton réseau NetBird. Touche **Créer une nouvelle clé** et colle la nouvelle. |
| *Redémarrage du robot…* | Normal avec NetBird. Si ça dure, recharge la page au bout d'une minute. |
| *Erreur, nouvel essai en cours* | Avec WireGuard, la page dit pourquoi : vérifie que le serveur tourne, que son port UDP est ouvert, que les clés correspondent et qu'aucun autre appareil n'utilise la configuration du robot. Avec un autre service, si ça dure, [ouvre une issue](https://github.com/vistorx/CatWandConnect/issues/new/choose) avec le rapport de diagnostic. |
| *Demande une carte avec PSRAM* | Voir [Quelle carte ?](bom.fr.md#quelle-carte-). |
