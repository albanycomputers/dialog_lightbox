<?php
/**
 * @file
 * Switches a site's image displays from Colorbox to Dialog Lightbox.
 */

/**
 * Converts every Colorbox image formatter in a piece of configuration.
 *
 * Fields, Views, layouts and file displays store a formatter in slightly
 * different shapes, so this looks for the shape rather than for a location.
 *
 * @param array $data
 *   The configuration, changed in place.
 *
 * @return int
 *   The number of formatters converted.
 */
function _dialog_lightbox_convert_data(array &$data) {
  $count = 0;

  // Field instances and Views.
  if (($data['type'] ?? NULL) === 'colorbox' && is_array($data['settings'] ?? NULL)) {
    $data['type'] = 'dialog_lightbox';
    $data['settings'] = _dialog_lightbox_convert_settings($data['settings']);
    if (isset($data['module'])) {
      $data['module'] = 'dialog_lightbox';
    }
    $count++;
  }
  // Field blocks in layouts.
  if (($data['formatter'] ?? NULL) === 'colorbox') {
    $data['formatter'] = 'dialog_lightbox';
    $data['formatter_settings'] = _dialog_lightbox_convert_settings((array) ($data['formatter_settings'] ?? array()));
    $count++;
  }
  // File displays, which keep settings for each formatter.
  if (($data['formatter'] ?? NULL) === 'file_field_colorbox') {
    $data['formatter'] = 'file_field_dialog_lightbox';
    $settings = (array) ($data['settings']['file_field_colorbox'] ?? array());
    $data['settings']['file_field_dialog_lightbox'] = _dialog_lightbox_convert_settings($settings);
    unset($data['settings']['file_field_colorbox']);
    $count++;
  }

  foreach ($data as &$value) {
    if (is_array($value)) {
      $count += _dialog_lightbox_convert_data($value);
    }
  }

  return $count;
}

/**
 * Translates Colorbox formatter settings.
 *
 * @param array $old
 *   Settings from the Colorbox formatter.
 *
 * @return array
 *   Settings for the Dialog Lightbox formatter.
 */
function _dialog_lightbox_convert_settings(array $old) {
  $map = array(
    'colorbox_node_style' => 'image_style',
    'colorbox_node_style_first' => 'first_image_style',
    'colorbox_image_style' => 'lightbox_style',
    'colorbox_gallery' => 'gallery',
    'colorbox_gallery_custom' => 'gallery_custom',
    'colorbox_caption' => 'caption',
    'colorbox_caption_custom' => 'caption_custom',
    'colorbox_multivalue_index' => 'multivalue_index',
  );
  // Keep settings that other modules added to the display.
  $new = array_diff_key($old, $map) + field_info_formatter_settings('dialog_lightbox');
  foreach ($map as $old_key => $new_key) {
    if (isset($old[$old_key])) {
      $new[$new_key] = $old[$old_key];
    }
  }

  return $new;
}

/**
 * Checks whether any value in a piece of configuration mentions Colorbox.
 *
 * @param mixed $data
 *   The configuration.
 *
 * @return bool
 *   TRUE if it does. Setting names are ignored.
 */
function _dialog_lightbox_mentions_colorbox($data) {
  if (is_array($data)) {
    foreach ($data as $value) {
      if (_dialog_lightbox_mentions_colorbox($value)) {
        return TRUE;
      }
    }
    return FALSE;
  }
  return is_string($data) && stripos($data, 'colorbox') !== FALSE;
}

/**
 * Finds the configuration that uses Colorbox.
 *
 * @return array
 *   An array containing:
 *   - convert: Converted configuration, ready to save, keyed by config name.
 *     Each has 'kind', 'label', 'count' and 'data'.
 *   - other: Uses that cannot be converted, as 'kind' and 'label' arrays keyed
 *     by config name.
 */
function _dialog_lightbox_scan() {
  $kinds = array(
    'field.instance.' => t('Field'),
    'views.view.' => t('View'),
    'layout.' => t('Layout'),
    'file_display.' => t('File display'),
    'block.' => t('Block'),
  );
  $found = array('convert' => array(), 'other' => array());

  foreach ($kinds as $prefix => $kind) {
    foreach (config_get_names_with_prefix($prefix) as $name) {
      $data = config($name)->get();
      if (!is_array($data)) {
        continue;
      }
      if ($prefix == 'field.instance.') {
        $label = $data['entity_type'] . ' / ' . $data['bundle'] . ' / ' . $data['label'];
      }
      else {
        $label = $data['human_name'] ?? $data['title'] ?? $data['label'] ?? $data['type'] ?? $name;
      }
      $row = array(
        'kind' => $kind,
        'label' => is_string($label) && $label !== '' ? $label : $name,
      );

      if ($count = _dialog_lightbox_convert_data($data)) {
        // The same as saving in the Views UI: a view that came with a module is
        // now overridden, and can be reverted.
        if ($prefix == 'views.view.' && !empty($data['module'])) {
          $data['storage'] = VIEWS_STORAGE_OVERRIDE;
        }
        $found['convert'][$name] = $row + array(
          'count' => $count,
          'data' => $data,
        );
      }
      if (_dialog_lightbox_mentions_colorbox($data)) {
        $found['other'][$name] = $row;
      }
    }
  }

  if (module_exists('uc_product') && config_get('uc_product.settings', 'uc_product_image_widget') === 'colorbox') {
    $data = config('uc_product.settings')->get();
    $data['uc_product_image_widget'] = 'dialog_lightbox';
    $found['convert']['uc_product.settings'] = array(
      'kind' => t('Ubercart'),
      'label' => t('Product images'),
      'count' => 1,
      'data' => $data,
    );
  }

  return $found;
}

/**
 * Counts the content that mentions Colorbox in a text field.
 *
 * @return array
 *   Numbers of field values, keyed by field name.
 */
function _dialog_lightbox_scan_text() {
  $counts = array();
  $text_types = array('text', 'text_long', 'text_with_summary');
  foreach (field_info_fields() as $field_name => $field) {
    if (!in_array($field['type'], $text_types) || $field['storage']['type'] != 'field_sql_storage') {
      continue;
    }
    $count = db_select(_field_sql_storage_tablename($field), 'f')
      ->condition('f.' . _field_sql_storage_columnname($field_name, 'value'), '%' . db_like('colorbox') . '%', 'LIKE')
      ->condition('f.deleted', 0)
      ->countQuery()
      ->execute()
      ->fetchField();
    if ($count) {
      $counts[$field_name] = (int) $count;
    }
  }

  return $counts;
}

/**
 * Lists what would stop working if Colorbox were turned off.
 *
 * @param array $other
 *   Configuration that cannot be converted, from _dialog_lightbox_scan().
 *
 * @return array
 *   HTML list items.
 */
function _dialog_lightbox_colorbox_blockers(array $other) {
  $items = array();

  foreach ($other as $name => $row) {
    $items[] = t('@kind: @label (@name)', array(
      '@kind' => $row['kind'],
      '@label' => $row['label'],
      '@name' => $name,
    ));
  }
  foreach (_dialog_lightbox_scan_text() as $field_name => $count) {
    $items[] = format_plural($count, '1 piece of content mentions Colorbox in the text field @field.', '@count pieces of content mention Colorbox in the text field @field.', array('@field' => $field_name));
  }

  if (module_exists('colorbox')) {
    $config = config('colorbox.settings');
    if ($config->get('colorbox_load')) {
      $items[] = t('"Colorbox load" is on. Links that use it, often to videos, will open as ordinary links.');
    }
    if ($config->get('colorbox_inline')) {
      $items[] = t('"Colorbox inline" is on. Links that use it to open part of a page will stop doing so.');
    }

    $modules = system_rebuild_module_data();
    foreach (array_keys($modules['colorbox']->required_by ?? array()) as $dependent) {
      if (module_exists($dependent)) {
        $items[] = t('The module %module needs Colorbox, so Colorbox cannot be turned off while it is on.', array('%module' => $modules[$dependent]->info['name']));
      }
    }
  }

  return $items;
}

/**
 * Form constructor for switching from Colorbox.
 *
 * @see dialog_lightbox_convert_form_submit()
 *
 * @ingroup forms
 */
function dialog_lightbox_convert_form($form, &$form_state) {
  $found = _dialog_lightbox_scan();

  $form['help'] = array(
    '#type' => 'help',
    '#markup' => t('Dialog Lightbox has no settings of its own. To use it, choose the <em>Dialog Lightbox</em> format for an image field under Manage Displays, or in a View. If this site uses Colorbox, you can switch its images over here.'),
  );

  if (!$found['convert']) {
    $form['none'] = array(
      '#markup' => '<p>' . t('No image displays use Colorbox.') . '</p>',
    );
  }
  else {
    $options = array();
    foreach ($found['convert'] as $name => $row) {
      $options[$name] = array(
        'kind' => check_plain($row['kind']),
        'label' => check_plain($row['label']),
        'count' => $row['count'],
        'name' => check_plain($name),
      );
    }
    $intro = t('These image displays use Colorbox. Their image styles, galleries and captions are kept. There is no undo, so back up the site configuration first.');
    if (module_exists('config') && user_access('synchronize configuration')) {
      $intro .= ' ' . l(t('Export the site configuration'), 'admin/config/development/configuration/full/export');
    }
    $form['intro'] = array(
      '#markup' => '<p>' . $intro . '</p>',
    );
    $form['items'] = array(
      '#type' => 'tableselect',
      '#header' => array(
        'kind' => t('Type'),
        'label' => t('Name'),
        'count' => t('Displays'),
        'name' => t('Configuration'),
      ),
      '#options' => $options,
      '#default_value' => array_fill_keys(array_keys($options), TRUE),
    );
    $form['actions'] = array('#type' => 'actions');
    $form['actions']['submit'] = array(
      '#type' => 'submit',
      '#value' => t('Switch selected to Dialog Lightbox'),
    );
  }

  if ($blockers = _dialog_lightbox_colorbox_blockers($found['other'])) {
    $form['blockers'] = array(
      '#theme' => 'item_list',
      '#title' => t('Check before turning Colorbox off'),
      '#items' => $blockers,
      '#weight' => 110,
    );
  }

  return $form;
}

/**
 * Form submission handler for dialog_lightbox_convert_form().
 */
function dialog_lightbox_convert_form_submit($form, &$form_state) {
  // Scanned again so that only current configuration is saved, whatever was
  // submitted and whatever changed since the page was opened.
  $found = _dialog_lightbox_scan();
  $selected = array_intersect_key($found['convert'], array_filter($form_state['values']['items']));

  if (!$selected) {
    backdrop_set_message(t('Nothing was selected, so nothing was changed.'), 'warning');
    return;
  }

  foreach ($selected as $name => $row) {
    config($name)->setData($row['data'])->save();
    watchdog('dialog_lightbox', 'Switched %name from Colorbox to Dialog Lightbox.', array('%name' => $name));
  }
  backdrop_flush_all_caches();

  backdrop_set_message(format_plural(count($selected), 'Switched 1 item to Dialog Lightbox.', 'Switched @count items to Dialog Lightbox.'));
}
