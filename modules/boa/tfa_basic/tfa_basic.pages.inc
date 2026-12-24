<?php

/**
 * @file
 * The pages where an account sets up its second sign-in step.
 */

/**
 * The account's page about its second step.
 */
function tfa_basic_overview($form, &$form_state, $account) {
  $path = 'user/' . $account->uid . '/security/tfa';
  $output['info'] = array(
    '#markup' => '<p>' . t('With two-factor sign-in you enter a code from an app after your password. Somebody who knows only your password cannot sign in as you.') . '</p>',
  );
  if (!tfa_basic_enrolled($account)) {
    $output['status'] = array(
      '#markup' => '<p>' . t('It is off for your account.') . '</p>',
    );
    $output['setup'] = array(
      '#markup' => '<p>' . l(t('Set up two-factor sign-in'), $path . '/app-setup') . '</p>',
    );
    return $output;
  }
  $data = tfa_basic_get_tfa_data($account);
  $recovery = new TfaBasicRecoveryCode(array('uid' => $account->uid));
  $output['status'] = array(
    '#markup' => '<p>' . t('It is <strong>on</strong> for your account since @date.', array('@date' => format_date($data['saved']))) . ' '
      . format_plural(count($recovery->getCodes()), 'You have 1 unused recovery code.', 'You have @count unused recovery codes.') . '</p>',
  );
  $links = array(
    l(t('Use another phone or app'), $path . '/app-setup'),
    l(t('Get new recovery codes'), $path . '/recovery-codes'),
  );
  if (tfa_basic_disable_access($account)) {
    $links[] = l(t('Switch it off'), $path . '/disable');
  }
  $output['links'] = array(
    '#markup' => theme('item_list', array('items' => $links)),
  );
  if (tfa_basic_tfa_required($account)) {
    $output['required'] = array(
      '#markup' => '<p>' . t('This server requires it of administrators, so it cannot be switched off here.') . '</p>',
    );
  }
  return $output;
}

/**
 * The form that switches the second step off for the own account.
 */
function tfa_basic_disable_form($form, &$form_state, $account) {
  $form_state['storage']['account'] = $account;
  $form['notice'] = array(
    '#markup' => '<p>' . t('Your account will ask for the password alone. The app and your recovery codes will no longer work for it. You can set it up again at any time.') . '</p>',
  );
  $form['current_pass'] = _tfa_basic_password_field();
  $form['actions'] = array('#type' => 'actions');
  $form['actions']['submit'] = array(
    '#type' => 'submit',
    '#value' => t('Switch off'),
  );
  $form['actions']['cancel'] = _tfa_basic_cancel_button('tfa_basic_disable_form_submit');
  return $form;
}

/**
 * Disable form validate.
 */
function tfa_basic_disable_form_validate($form, &$form_state) {
  _tfa_basic_check_password($form_state['storage']['account'], $form_state);
}

/**
 * Disable form submit.
 */
function tfa_basic_disable_form_submit($form, &$form_state) {
  $account = $form_state['storage']['account'];
  if ($form_state['values']['op'] !== $form_state['values']['cancel']) {
    tfa_basic_switch_off($account);
    drupal_set_message(t('Two-factor sign-in is switched off for your account.'));
  }
  $form_state['redirect'] = 'user/' . $account->uid . '/security/tfa';
}

/**
 * The set-up, a step a page: the password, the app, the recovery codes.
 *
 * An account that has a second step already changes the app or gets new codes,
 * one step after its password. Nothing is stored before the last step.
 */
function tfa_basic_setup_form($form, &$form_state, $account, $method = 'tfa_basic_totp') {
  $form['account'] = array(
    '#type' => 'value',
    '#value' => $account,
  );
  if (empty($form_state['storage'])) {
    if (!tfa_basic_enrolled($account) && !empty($_SESSION['pass_reset_' . $account->uid])) {
      // Signed in by a one-time link, which stands for a password the person
      // does not know, here as on the page where the password is changed.
      $form_state['storage'] = array();
      _tfa_basic_first_step($form_state, $account, $method);
      $form_state['cache'] = TRUE;
    }
    else {
      if (tfa_basic_tfa_required($account) && !tfa_basic_enrolled($account)) {
        $form['required'] = array(
          '#markup' => '<p>' . t('This server requires two-factor sign-in of administrators. Set it up now to go on to the control panel. You need an authenticator app on your phone or computer.') . '</p>',
        );
      }
      $form['current_pass'] = _tfa_basic_password_field();
      $form['actions'] = array('#type' => 'actions');
      $form['actions']['submit'] = array(
        '#type' => 'submit',
        '#value' => t('Continue'),
      );
      $form['actions']['cancel'] = _tfa_basic_cancel_button('tfa_basic_setup_form_submit');
      return $form;
    }
  }

  $step = $form_state['storage']['step'];
  if (!isset($form_state['storage'][$step])) {
    $context = array('uid' => $account->uid);
    $plugin = $step == 'tfa_basic_totp' ? new TfaTotpSetup($context) : new TfaBasicRecoveryCodeSetup($context);
    $form_state['storage'][$step] = new TfaSetup($plugin, $context);
  }
  $form = $form_state['storage'][$step]->getForm($form, $form_state);
  $form['actions']['cancel'] = _tfa_basic_cancel_button('tfa_basic_setup_form_submit');
  return $form;
}

/**
 * Notes which steps come after the password.
 */
function _tfa_basic_first_step(&$form_state, $account, $method) {
  $form_state['storage']['full_setup'] = !tfa_basic_enrolled($account);
  $form_state['storage']['step'] = $form_state['storage']['full_setup'] ? 'tfa_basic_totp' : $method;
}

/**
 * The field for the current password.
 */
function _tfa_basic_password_field() {
  return array(
    '#type' => 'password',
    '#title' => t('Your current password'),
    '#size' => 25,
    '#required' => TRUE,
    '#attributes' => array('autocomplete' => 'current-password', 'autofocus' => 'autofocus'),
  );
}

/**
 * The button that leaves a form without a change.
 */
function _tfa_basic_cancel_button($submit) {
  return array(
    '#type' => 'submit',
    '#value' => t('Cancel'),
    '#limit_validation_errors' => array(),
    '#submit' => array($submit),
    '#weight' => 10,
  );
}

/**
 * Checks the current password as user_validate_current_pass() does.
 */
function _tfa_basic_check_password($account, $form_state) {
  require_once DRUPAL_ROOT . '/' . variable_get('password_inc', 'includes/password.inc');
  if (!user_check_password($form_state['values']['current_pass'], $account)) {
    form_set_error('current_pass', t('This is not your current password.'));
  }
}

/**
 * Setup form validate.
 */
function tfa_basic_setup_form_validate($form, &$form_state) {
  if (isset($form_state['values']['current_pass'])) {
    _tfa_basic_check_password($form['account']['#value'], $form_state);
  }
  elseif (!empty($form_state['storage']['step'])) {
    $setup = $form_state['storage'][$form_state['storage']['step']];
    if (!$setup->validateForm($form, $form_state)) {
      foreach ($setup->getErrorMessages() as $element => $message) {
        form_set_error($element, $message);
      }
    }
  }
}

/**
 * Setup form submit.
 */
function tfa_basic_setup_form_submit($form, &$form_state) {
  $account = $form['account']['#value'];
  $form_state['redirect'] = 'user/' . $account->uid . '/security/tfa';
  if ($form_state['values']['op'] === $form_state['values']['cancel']) {
    drupal_set_message(t('Nothing was changed.'));
    return;
  }
  if (isset($form_state['values']['current_pass'])) {
    _tfa_basic_first_step($form_state, $account, $form_state['build_info']['args'][1]);
    $form_state['rebuild'] = TRUE;
    return;
  }
  $storage = &$form_state['storage'];
  if (!$storage['full_setup'] && !tfa_basic_enrolled($account)) {
    drupal_set_message(t('Two-factor sign-in was switched off for your account in the meantime. Nothing was saved. You can set it up again.'), 'warning');
    return;
  }
  if ($storage['full_setup'] && $storage['step'] == 'tfa_basic_totp') {
    // The app works. It counts once the person has the recovery codes too.
    $storage['step'] = 'tfa_basic_recovery_code';
    $form_state['rebuild'] = TRUE;
    return;
  }

  $steps = $storage['full_setup'] ? array('tfa_basic_totp', 'tfa_basic_recovery_code') : array($storage['step']);
  $transaction = db_transaction();
  try {
    foreach ($steps as $step) {
      $storage[$step]->submitForm($form, $form_state);
    }
    if ($storage['full_setup']) {
      tfa_basic_setup_save_data($account, array('plugins' => $steps));
    }
  }
  catch (Exception $e) {
    $transaction->rollback();
    watchdog_exception('tfa_basic', $e);
    drupal_set_message(t('Two-factor sign-in could not be set up. Nothing was changed. Please tell the administrator of the server.'), 'error');
    return;
  }
  unset($transaction);

  if (in_array('tfa_basic_totp', $steps)) {
    // Who signed in without this app's codes signs in again, except here.
    drupal_session_destroy_uid($account->uid);
    drupal_session_regenerate();
    tfa_forget_wrong_codes($account);
    module_invoke_all('tfa_basic_set_up', $account);
    drupal_mail('tfa_basic', 'tfa_basic_tfa_enabled', $account->mail, user_preferred_language($account), array('account' => $account));
    watchdog('tfa_basic', 'Two-factor sign-in set up for %name.', array('%name' => $account->name), WATCHDOG_NOTICE);
  }
  drupal_set_message($storage['full_setup'] ? t('Two-factor sign-in is on for your account. From now on it asks for a code after your password.') : t('Your change is saved.'));
  if (!empty($_SESSION['pass_reset_' . $account->uid])) {
    // On to where the one-time link was leading: a new password.
    $form_state['redirect'] = array('user/' . $account->uid . '/edit', array('query' => array('pass-reset-token' => $_SESSION['pass_reset_' . $account->uid])));
  }
}
