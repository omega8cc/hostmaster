<?php

/**
 * @file class for TFA Basic
 */

/**
 * Class TfaBasicRecoveryCode
 */
class TfaBasicRecoveryCode extends TfaBasePlugin implements TfaValidationPluginInterface {

  /**
   * @var string
   */
  protected $usedCode;

  public function __construct(array $context) {
    parent::__construct($context);
    $this->encryptionKey = tfa_basic_secret_key();
  }

  /**
   * @copydoc TfaBasePlugin::ready()
   */
  public function ready() {
    $codes = $this->getCodes();
    return !empty($codes);
  }

  /**
   * @copydoc TfaBasePlugin::getForm()
   */
  public function getForm(array $form, array &$form_state) {
    $form['recover'] = array(
      '#type' => 'textfield',
      '#title' => t('One of your recovery codes'),
      '#required' => TRUE,
      '#description' => t('You got them when you set up two-factor sign-in. They look like 123 45 678, and each works once. Without one, ask the administrator of the server.'),
      '#size' => 16,
      '#maxlength' => 20,
      '#attributes' => array('autocomplete' => 'off', 'inputmode' => 'numeric', 'autofocus' => 'autofocus'),
    );
    $form['actions']['#type'] = 'actions';
    $form['actions']['login'] = array(
      '#type' => 'submit',
      '#value' => t('Sign in'),
    );
    return $form;
  }

  /**
   * @copydoc TfaBasePlugin::validateForm()
   */
  public function validateForm(array $form, array &$form_state) {
    if (!$this->validate($form_state['values']['recover'])) {
      return FALSE;
    }
    // Used up here and not after the form: of two sign-ins with one code at
    // the same moment only one changes the row.
    $num = db_update('tfa_recovery_code')
      ->fields(array('used' => REQUEST_TIME))
      ->condition('id', $this->usedCode)
      ->condition('uid', $this->context['uid'])
      ->condition('used', 0)
      ->execute();
    if (!$num) {
      $this->isValid = FALSE;
      $this->errorMessages['recover'] = t('This recovery code is not right, or it was used already.');
      return FALSE;
    }
    watchdog('tfa_basic', 'Used TFA recovery code !id by user !uid', array('!id' => $this->usedCode, '!uid' => $this->context['uid']), WATCHDOG_NOTICE);
    return TRUE;
  }

  /**
   * Get unused recovery codes.
   *
   * @todo consider returning used codes so validate() can error with
   * appropriate message
   *
   * @return array
   *   Array of codes indexed by ID.
   */
  public function getCodes() {
    // Lookup codes for account and decrypt.
    $codes = array();
    $result = db_query("SELECT id, code FROM {tfa_recovery_code} WHERE uid = :uid AND used = 0", array(':uid' => $this->context['uid']));
    if (!empty($result)) {
      foreach ($result as $data) {
        $encrypted = base64_decode($data->code);
        // trim() prevents extraneous escape characters.
        $code = trim($this->decrypt($encrypted));
        if (preg_match('/^\d{3} \d{2} \d{3}$/D', $code)) {
          $codes[$data->id] = $code;
        }
      }
    }
    return $codes;
  }

  /**
   * @copydoc TfaBasePlugin::validate()
   */
  protected function validate($code) {
    $this->isValid = FALSE;
    // Get codes and compare.
    $codes = $this->getCodes();
    if (empty($codes)) {
      $this->errorMessages['recover'] = t('This account has no unused recovery code left. Please ask the administrator of the server.');
      return FALSE;
    }
    // Remove empty spaces.
    $code = preg_replace('/\s+/', '', $code);
    foreach ($codes as $id => $stored) {
      // Remove spaces from stored code.
      if (str_replace(' ', '', $stored) === $code) {
        $this->isValid = TRUE;
        $this->usedCode = $id;
        return $this->isValid;
      }
    }
    $this->errorMessages['recover'] = t('This recovery code is not right, or it was used already.');
    return $this->isValid;
  }

}

/**
 * Class TfaBasicRecoveryCode
 */
class TfaBasicRecoveryCodeSetup extends TfaBasicRecoveryCode implements TfaSetupPluginInterface {

  /**
   * @var int
   */
  protected $codeLimit;

  /**
   * @var array
   */
  protected $codes;

  public function __construct(array $context) {
    parent::__construct($context);
    $this->codeLimit = variable_get('tfa_recovery_codes_amount', 10);
  }

  /**
   * @copydoc TfaSetupPluginInterface::getSetupForm()
   */
  public function getSetupForm(array $form, array &$form_state) {

    $this->codes = $this->generateCodes();

    $form['codes'] = array(
      '#type' => 'item',
      '#title' => t('Your recovery codes'),
      '#description' => t('Print them or write them down now: they are not shown again. Each lets you in once, if your phone is lost or broken. Older ones stop working.'),
      '#markup' => theme('item_list', array('items' => $this->codes)),
      '#attributes' => array('class' => array('recovery-codes')),
    );
    $form['actions']['#type'] = 'actions';
    $form['actions']['save'] = array(
      '#type' => 'submit',
      '#value' => t('I have saved these codes'),
    );

    return $form;
  }

  /**
   * @copydoc TfaSetupPluginInterface::validateSetupForm()
   */
  public function validateSetupForm(array $form, array &$form_state) {
    // Do nothing, TfaBasicRecoveryCodeSetup has no form inputs.
    return TRUE;
  }

  /**
   * @copydoc TfaSetupPluginInterface::submitSetupForm()
   */
  public function submitSetupForm(array $form, array &$form_state) {
    $this->storeCodes($this->codes);
    return TRUE;
  }

  /**
   * Delete existing codes.
   *
   * @return int
   */
  public function deleteCodes() {
    // Delete any existing codes.
    $num_deleted = db_delete('tfa_recovery_code')
      ->condition('uid', $this->context['uid'])
      ->execute();
    return $num_deleted;
  }

  /**
   * Overide TfaBasePlugin::generate().
   *
   * @return string
   */
  protected function generate() {
    $code = $this->generateBlock(3) . ' ' . $this->generateBlock(2) . ' ' . $this->generateBlock(3);
    return $code;
  }

  /**
   * Generate block of random digits, each as likely as another.
   *
   * @param int $length
   * @return string
   */
  protected function generateBlock($length) {
    $block = '';
    while (strlen($block) < $length) {
      $byte = ord(drupal_random_bytes(1));
      // 250 to 255 would give the digits 0 to 5 more often.
      if ($byte < 250) {
        $block .= $byte % 10;
      }
    }
    return $block;
  }

  /**
   * Generate recovery codes.
   *
   * Note, these are un-encrypted codes. For any long-term storage be sure to
   * encrypt.
   *
   * @return array
   */
  protected function generateCodes() {
    $codes = array();
    for ($i = 0; $i < $this->codeLimit; $i++) {
      $codes[] = $this->generate();
    }
    return $codes;
  }

  /**
   * Save codes for account.
   *
   * @param array $codes
   */
  protected function storeCodes($codes) {
    $num_deleted = $this->deleteCodes();
    // Encrypt code for storage.
    foreach ($codes as $code) {
      $encrypted = $this->encrypt($code);
      // Data is binary so store base64 encoded.
      $record = array(
        'uid' => $this->context['uid'],
        'code' => base64_encode($encrypted),
        'created' => REQUEST_TIME
      );
      drupal_write_record('tfa_recovery_code', $record);
    }

    $message = 'Saved recovery codes for user !uid';
    if ($num_deleted) {
      $message .= ' and deleted !del old codes';
    }
    watchdog('tfa_basic', $message, array('!uid' => $this->context['uid'], '!del' => $num_deleted), WATCHDOG_INFO);
  }
}
