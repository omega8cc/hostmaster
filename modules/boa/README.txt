Modules this profile carries itself
===================================

Every other module of the panel comes from the make file. These two get no new
releases for Drupal 7 on drupal.org, so the profile holds its own copies, and a
panel always has the ones that belong to it. Nothing downloads them.

  Folder      Ours            Made from
  tfa         7.x-2.4-boa.2   tfa 7.x-2.4, drupal.org, 2 October 2024
                              sha256 of the tarball: 6113a4198c423515251f08426402cd18
                                                     13f78bf304f66a4e3b72a4b3078406ed
  tfa_basic   7.x-1.3-boa.2   tfa_basic 7.x-1.3, gitlab.com/tag1consulting/public/tfa_basic,
                              branch 7.x-1.x-d7es, 16 July 2025, commit
                              099355ac9db8e385ed4ccc22574b3c84e3a1fc0a

The number after "boa." goes up with every change here. "drush8 @hostmaster
two-factor-state" shows what a panel runs where they are on, their .info files
anywhere. A new release of either is taken in as one commit with its files as
released, then the changes below on top of it.

They are off in every panel until the administrator of the server switches
two-factor sign-in on. One kind of panel has them on without that: its package
brought tfa 7.x-2.1 and tfa_basic 7.x-1.1 until October 2026, off, and somebody
switched them on in its list of modules. There they stay on, and what the
accounts set up goes on working, with the app and the recovery codes as the two
ways. What tfa 7.x-2.0 hid with Mcrypt, until March 2021, cannot be read: such
an account is refused until its second step is switched off for it. The security
notices they answer:

  SA-CONTRIB-2024-043  a new session before the code is asked for: in tfa 7.x-2.4
  SA-CONTRIB-2025-085  nobody reads another account's recovery codes: in tfa_basic
                       7.x-1.3. tfa itself has no such page.


What is different from the releases, and why
--------------------------------------------

tfa
  - No settings page and no permission for it: the server's administrator decides,
    not somebody signed in to the panel.
  - OpenSSL only. The release takes Mcrypt where a PHP has no OpenSSL, and what one
    of them writes the other cannot always read.
  - Wrong codes are counted across sign-ins: a new sign-in with the right password
    set the count back. A second count holds for the account from all addresses.
  - The limit holds for recovery codes too, whose form Drupal keeps: it was looked
    at only after the code. A kept form works on its own account's page alone, and
    an empty field is no wrong code.
  - Who is signed in and comes back to the page for the code gets to the account
    page. A sign-in that another one or a new password ended says that it is over,
    and an account blocked in the middle gets no session.
  - A sign-in without a second step leaves nothing in the session.

tfa_basic
  - No text messages, trusted browsers or help step.
  - The key of the app is shown as text and as a link, once. The release has its
    picture drawn by a server of Google's, with the key in the address, when a
    JavaScript library is missing.
  - Recovery codes are shown once, at the set-up, and cannot be read again. Each
    of their digits is as likely as another; in the release most began with 1 or 2.
  - The set-up counts when its last step is done. The release stored the app's key
    after the first one, and asked for its codes from then on.
  - An account whose key cannot be read is refused. The release let it in with the
    password.
  - A code works once also when it is sent twice at the same moment, and the code
    that proved the app at the set-up counts as used.
  - The set-up ends the other sessions of the account, which had only a password.
    Switched on after a while off, so does the panel for each account that has a
    second step. With this module off, tfa asks nobody.
  - The pages open to the account itself alone, not to who administers accounts.
  - Whoever has to have it is led to the set-up page after the password. The
    release refused the sign-in.
  - Keys and codes are hidden with a key of the module's own, kept in the database
    with them, so that a moved or restored panel still reads them. On a
    panel that had the release on it is the key the release used: Drupal's
    private one, or the one it was given, however short.
  - tfa_basic_check_sign_in() for a sign-in that has no page, and the Drush commands
    two-factor-off, two-factor-state and two-factor-mode.
  - The rows of a deleted account go with it.
