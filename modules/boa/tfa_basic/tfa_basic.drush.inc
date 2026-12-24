<?php

/**
 * @file
 * Drush commands for the administrator of the server.
 *
 * PHP 5.6 floor. Drush knows them only while the module is on.
 */

/**
 * Implements hook_drush_command().
 */
function tfa_basic_drush_command() {
  $items['two-factor-off'] = array(
    'description' => dt('Switch two-factor sign-in off for one account that lost its phone and recovery codes.'),
    'arguments' => array('account' => dt('The name, the e-mail address or the number of the account.')),
    'required-arguments' => TRUE,
    'bootstrap' => DRUSH_BOOTSTRAP_DRUPAL_FULL,
  );
  $items['two-factor-state'] = array(
    'description' => dt('Show the version of the modules, whether two-factor sign-in is on, of whom it is required and which accounts have it.'),
    'bootstrap' => DRUSH_BOOTSTRAP_DRUPAL_FULL,
  );
  $items['two-factor-mode'] = array(
    'description' => dt('Let every account choose, or require two-factor sign-in of the administrator role. BOA runs this at each upgrade by the setting of the server.'),
    'arguments' => array('mode' => dt('"choose" or "administrators".')),
    'required-arguments' => TRUE,
    'bootstrap' => DRUSH_BOOTSTRAP_DRUPAL_FULL,
  );
  return $items;
}

/**
 * Whether the panel has the second step; says so when it has not.
 */
function _tfa_basic_drush_is_on() {
  if (module_exists('tfa_basic') && variable_get('tfa_enabled', 0)) {
    return TRUE;
  }
  drush_print(dt('Two-factor sign-in is off on this control panel: every account signs in with its password.'));
  return FALSE;
}

/**
 * Drush callback: lets one account in with its password again.
 */
function drush_tfa_basic_two_factor_off($who) {
  if (!_tfa_basic_drush_is_on()) {
    return;
  }
  $account = user_load_by_name($who);
  if (!$account) {
    $account = user_load_by_mail($who);
  }
  if (!$account && ctype_digit((string) $who)) {
    $account = user_load($who);
  }
  if (!$account || !$account->uid) {
    return drush_set_error('TFA_BASIC_NO_ACCOUNT', dt('There is no account "@who". Nothing was changed.', array('@who' => $who)));
  }
  $words = array('@name' => $account->name, '@uid' => $account->uid, '@mail' => $account->mail);
  if (!tfa_basic_enrolled($account)) {
    drush_print(dt('The account @name (number @uid) has no two-factor sign-in. Nothing was changed.', $words));
    return;
  }
  $words['@codes'] = tfa_basic_switch_off($account);
  drush_print(dt('Two-factor sign-in is switched off for the account @name (number @uid).', $words));
  drush_print(dt('It signs in with its password alone now. Its app and its @codes unused recovery codes no longer work.', $words));
  if (tfa_basic_tfa_required($account)) {
    drush_print(dt('This server requires two-factor sign-in of administrators: after the password the account is led to the page where it sets it up again.'));
  }
  drush_print(dt('A notice was sent to @mail.', $words));
}

/**
 * Drush callback: the state, one fact a line.
 */
function drush_tfa_basic_two_factor_state() {
  // drush pm-info and pm-list leave hidden modules out.
  $versions = array();
  foreach (array('tfa', 'tfa_basic') as $module) {
    $info = drupal_parse_info_file(drupal_get_path('module', $module) . '/' . $module . '.info');
    $versions[] = $module . ' ' . (empty($info['version']) ? 'unknown' : $info['version']);
  }
  drush_print(dt('modules: @versions', array('@versions' => implode(', ', $versions))));
  if (!_tfa_basic_drush_is_on()) {
    return;
  }
  $roles = array_filter(variable_get('tfa_basic_roles_require', array()));
  $names = array_intersect_key(user_roles(TRUE), $roles);
  drush_print(dt('two-factor sign-in: on'));
  drush_print(dt('required of: @who', array('@who' => $roles ? implode(', ', array_merge(array('the first account'), $names)) : 'nobody')));
  $with = $without = array();
  foreach (user_load_multiple(array(), array('status' => 1)) as $account) {
    if (!$account->uid) {
      continue;
    }
    if (tfa_basic_enrolled($account)) {
      $with[] = $account->name;
    }
    elseif (tfa_basic_tfa_required($account)) {
      $without[] = $account->name;
    }
  }
  drush_print(dt('accounts that have it: @who', array('@who' => $with ? implode(', ', $with) : 'none')));
  drush_print(dt('accounts that still have to set it up: @who', array('@who' => $without ? implode(', ', $without) : 'none')));
}

/**
 * Drush callback: whom the panel asks for a second step.
 */
function drush_tfa_basic_two_factor_mode($mode) {
  if (!module_exists('tfa_basic')) {
    return drush_set_error('TFA_BASIC_OFF', dt('The tfa_basic module is not enabled. Nothing was changed.'));
  }
  if (!in_array($mode, array('choose', 'administrators'), TRUE)) {
    return drush_set_error('TFA_BASIC_MODE', dt('The mode is "choose" or "administrators". Nothing was changed.'));
  }
  $new = tfa_basic_set_mode($mode == 'administrators');
  drush_print('two-factor-mode: ' . $mode . ($new ? ' new' : ' as before'));
}

/**
 * Implements hook_sql_sync_sanitize().
 */
function tfa_basic_drush_sql_sync_sanitize($site) {
  $sql = "TRUNCATE TABLE tfa_totp_seed;";
  $sql .= "TRUNCATE TABLE tfa_recovery_code;";
  $sql .= "TRUNCATE TABLE tfa_accepted_code;";
  $sql .= "UPDATE tfa_user_settings SET status = 0;";
  drush_sql_register_post_sync_op('tfa_basic', dt('Remove sensitive TFA data.'), $sql);
}
