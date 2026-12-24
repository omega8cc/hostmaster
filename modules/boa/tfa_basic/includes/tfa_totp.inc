<?php

/**
 * @file classes for tfa_totp
 */

/**
 * Class TfaTotp
 */
class TfaTotp extends TfaBasePlugin implements TfaValidationPluginInterface {

  /**
   * @var PHPGangsta_GoogleAuthenticator
   */
  protected $ga;

  /**
   * @var int
   */
  protected $timeSkew;

  /**
   * @var bool
   */
  protected $alreadyAccepted;

  /**
   * @copydoc TfaBasePlugin::__construct()
   */
  public function __construct(array $context) {
    parent::__construct($context);
    $this->ga = new PHPGangsta_GoogleAuthenticator();
    // Allow codes within tolerance range of 3 * 30 second units.
    $this->timeSkew = variable_get('tfa_basic_time_skew', 3);
    $this->encryptionKey = tfa_basic_secret_key();
    $this->alreadyAccepted = FALSE;
  }

  /**
   * @copydoc TfaBasePlugin::ready()
   */
  public function ready() {
    // A set-up that was not finished is none.
    return tfa_basic_enrolled((object) array('uid' => $this->context['uid'])) && $this->getSeed() !== FALSE;
  }

  /**
   * @copydoc TfaValidationPluginInterface::getForm()
   */
  public function getForm(array $form, array &$form_state) {
    $form['code'] = array(
      '#type' => 'textfield',
      '#title' => t('Code from your app'),
      '#description' => t('The @length digits your authenticator app shows for this control panel now.', array('@length' => $this->codeLength)),
      '#required' => TRUE,
      '#size' => 12,
      '#maxlength' => 20,
      '#attributes' => array('autocomplete' => 'one-time-code', 'inputmode' => 'numeric', 'autofocus' => 'autofocus'),
    );
    $form['actions']['#type'] = 'actions';
    $form['actions']['login'] = array(
      '#type' => 'submit',
      '#value' => t('Sign in'),
    );

    return $form;
  }

  /**
   * @copydoc TfaValidationPluginInterface::validateForm()
   */
  public function validateForm(array $form, array &$form_state) {
    $code = $form_state['values']['code'];
    // Right only for the sign-in that notes it as used, see there.
    if ($this->validate($code) && $this->storeAcceptedCode($code)) {
      return TRUE;
    }
    $this->isValid = FALSE;
    $this->errorMessages['code'] = $this->alreadyAccepted
      ? t('This code was used already. Please wait until the app shows a new one.')
      : $this->wrongCodeMessage();
    return FALSE;
  }

  /**
   * What a person reads after a wrong code.
   *
   * A clock that is wrong is the one reason a person cannot see.
   */
  protected function wrongCodeMessage() {
    return t('This code is not right. If the next ones are refused too, check that the clock of your phone is right: a code counts for about @seconds seconds before and after its time. This server thinks it is @time (UTC).', array(
      '@seconds' => 30 * $this->timeSkew,
      '@time' => gmdate('H:i:s'),
    ));
  }

  /**
   * @copydoc TfaBasePlugin::validate()
   */
  protected function validate($code) {
    // Strip whitespace.
    $code = preg_replace('/\s+/', '', $code);
    if ($this->alreadyAcceptedCode($code)) {
      $this->isValid = FALSE;
    }
    else {
      // Get OTP seed.
      $seed = $this->getSeed();
      $this->isValid = ($seed && $this->ga->verifyCode($seed, $code, $this->timeSkew));
    }
    return $this->isValid;
  }

  /**
   * Notes a code as used.
   *
   * The table takes a code of an account once. So of two sign-ins that send
   * the same one in the same moment the database lets one through, whatever
   * either of them had read before.
   *
   * @param string $code
   *
   * @return bool
   *   FALSE when the code was used already.
   */
  protected function storeAcceptedCode($code) {
    $code = preg_replace('/\s+/', '', $code);
    try {
      db_insert('tfa_accepted_code')
        ->fields(array(
          'uid' => $this->context['uid'],
          'code_hash' => $this->codeHash($code),
          'time_accepted' => REQUEST_TIME,
        ))
        ->execute();
    }
    catch (PDOException $e) {
      if (substr((string) $e->getCode(), 0, 2) !== '23') {
        throw $e;
      }
      $this->alreadyAccepted = TRUE;
      return FALSE;
    }
    return TRUE;
  }

  /**
   * The stored form of a used code.
   *
   * Made with the module's own key, not Drupal's hash salt, which is another
   * one on the server a panel is moved to.
   */
  protected function codeHash($code) {
    return hash_hmac('sha256', $code, $this->encryptionKey);
  }

  /**
   * Whether code has recently been accepted.
   *
   * @param string $code
   * @return bool
   */
  protected function alreadyAcceptedCode($code) {
    $hash = $this->codeHash($code);
    $result = db_query(
      "SELECT code_hash FROM {tfa_accepted_code} WHERE uid = :uid AND code_hash = :code",
      array(':uid' => $this->context['uid'], ':code' => $hash)
    )->fetchAssoc();
    if (!empty($result)) {
      $this->alreadyAccepted = TRUE;
      return TRUE;
    }
    return FALSE;
  }

  /**
   * Get seed for this account.
   *
   * @return string Decrypted account OTP seed or FALSE if none exists.
   */
  protected function getSeed() {
    // Lookup seed for account and decrypt.
    $result = db_query("SELECT seed FROM {tfa_totp_seed} WHERE uid = :uid", array(':uid' => $this->context['uid']))->fetchAssoc();
    if (!empty($result)) {
      $encrypted = base64_decode($result['seed']);
      $seed = $this->decrypt($encrypted);
      // Another key can leave something here that is no seed, and the codes of
      // that are anybody's to work out.
      if (preg_match('/^[A-Z2-7]{16,}$/D', $seed)) {
        return $seed;
      }
    }
    return FALSE;
  }

  /**
   * Delete users seeds.
   *
   * @return int
   */
  public function deleteSeed() {
    $query = db_delete('tfa_totp_seed')
      ->condition('uid', $this->context['uid']);

    return $query->execute();
  }
}

/**
 * Class TfaTotpSetup
 */
class TfaTotpSetup extends TfaTotp implements TfaSetupPluginInterface {

  /**
   * @var string Un-encrypted seed.
   */
  protected $seed;

  /**
   * @copydoc TfaBasePlugin::__construct()
   */
  public function __construct(array $context) {
    parent::__construct($context);
    // Generate seed.
    $this->seed = $this->createSeed();
  }

  /**
   * @copydoc TfaSetupPluginInterface::getSetupForm()
   */
  public function getSetupForm(array $form, array &$form_state) {
    $form['app'] = array(
      '#markup' => '<p>' . t('You need an authenticator app on your phone or computer. Any app for time-based codes will do, for example Aegis, 2FAS, FreeOTP, Google Authenticator or Microsoft Authenticator.') . '</p>',
    );
    // Not a field of the form: the key is never sent back.
    $form['seed'] = array(
      '#prefix' => '<div class="form-item">',
      '#markup' => '<label for="tfa-key">' . t('Key for the app') . '</label>'
        . '<input type="text" id="tfa-key" class="form-text" size="32" readonly="readonly" autocomplete="off" spellcheck="false" value="' . check_plain(trim(chunk_split($this->seed, 4, ' '))) . '" />'
        . '<div class="description">' . t('Add an account in the app by typing or pasting this key, or <a href="@link">open an app on this device</a>. The key is shown only now.', array('@link' => $this->appLink())) . '</div>',
      '#suffix' => '</div>',
    );
    // Include code entry form.
    $form = $this->getForm($form, $form_state);
    unset($form['code']['#attributes']['autofocus']);
    $form['actions']['login']['#value'] = t('Continue');
    $form['code']['#description'] = t('Enter the @length digits the app shows now, to see that it works.', array('@length' => $this->codeLength));
    return $form;
  }

  /**
   * @copydoc TfaSetupPluginInterface::validateSetupForm()
   */
  public function validateSetupForm(array $form, array &$form_state) {
    if (!$this->validate($form_state['values']['code'])) {
      $this->errorMessages['code'] = $this->wrongCodeMessage();
      return FALSE;
    }
    else {
      return TRUE;
    }
  }

  /**
   * @copydoc TfaBasePlugin::validate()
   */
  protected function validate($code) {
    $code = preg_replace('/\s+/', '', $code);
    $this->code = $code;
    return $this->ga->verifyCode($this->seed, $code, $this->timeSkew);
  }

  /**
   * @copydoc TfaSetupPluginInterface::submitSetupForm()
   */
  public function submitSetupForm(array $form, array &$form_state) {
    // Write seed for user.
    $this->storeSeed($this->seed);
    // The code that proved the app is used up as well.
    $this->storeAcceptedCode($this->code);
    return TRUE;
  }

  /**
   * Create OTP seed for account.
   *
   * @return string Seed.
   */
  protected function createSeed() {
    return $this->ga->createSecret(24);
  }

  /**
   * Save seed for account.
   *
   * @param string $seed Seed.
   */
  protected function storeSeed($seed) {
    // Encrypt seed for storage.
    $encrypted = $this->encrypt($seed);
    // Data is binary so store base64 encoded.
    $record = array(
      'uid' => $this->context['uid'],
      'seed' => base64_encode($encrypted),
      'created' => REQUEST_TIME
    );

    // Whatever is there goes, one that cannot be read any more included.
    $this->deleteSeed();
    drupal_write_record('tfa_totp_seed', $record);
  }

  /**
   * The address an authenticator app on this device opens.
   *
   * It names the panel by its host: many panels share one site name.
   */
  protected function appLink() {
    $account = user_load($this->context['uid']);
    $host = rawurlencode((string) parse_url($GLOBALS['base_url'], PHP_URL_HOST));
    return 'otpauth://totp/' . $host . ':' . rawurlencode($account->name) . '?secret=' . $this->seed . '&issuer=' . $host;
  }

}
