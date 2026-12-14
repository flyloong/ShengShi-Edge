/*******************************************************************************
* Copyright (C) Maxim Integrated Products, Inc., All rights Reserved.
*
* This software is protected by copyright laws of the United States and
* of foreign countries. This material may also be protected by patent laws
* and technology transfer regulations of the United States and of foreign
* countries. This software is furnished under a license agreement and/or a
* nondisclosure agreement and may only be used or reproduced in accordance
* with the terms of those agreements. Dissemination of this information to
* any party or parties not specified in the license agreement and/or
* nondisclosure agreement is expressly prohibited.
*
* The above copyright notice and this permission notice shall be included
* in all copies or substantial portions of the Software.
*
* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
* OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
* IN NO EVENT SHALL MAXIM INTEGRATED BE LIABLE FOR ANY CLAIM, DAMAGES
* OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE,
* ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR
* OTHER DEALINGS IN THE SOFTWARE.
*
* Except as contained in this notice, the name of Maxim Integrated
* Products, Inc. shall not be used except as stated in the Maxim Integrated
* Products, Inc. Branding Policy.
*
* The mere transfer of this software does not imply any licenses
* of trade secrets, proprietary technology, copyrights, patents,
* trademarks, maskwork rights, or any other form of intellectual
* property whatsoever. Maxim Integrated Products, Inc. retains all
* ownership rights.
*******************************************************************************
*/

#include "gesture_lib.h"
#include "config.h"

#if defined(MAX25205_DEVICE)
#include "gesture_config_MAX25205.h"
#elif defined(MAX25405_DEVICE)
#include "gesture_config_MAX25405.h"
#endif

static const float PI = 3.14159;

// Initialize configuration structs to default values

void initRotationConfigStructToDefaults(RotationConfig *cfg)
{
  cfg->analog_rotation_factor = ANALOG_ROTATION_FACTOR;
  cfg->rotation_start_min_ms = ROTATION_START_MIN_MS;
  cfg->rotation_start_max_ms = ROTATION_START_MAX_MS;
  cfg->rotation_state_threshold = ROTATION_STATE_THRESHOLD;
  cfg->background_filter_alpha = ROTATION_BACKGROUND_FILTER_ALPHA;
  cfg->rotation_filter_alpha = ROTATION_FILTER_ALPHA;
  cfg->max_rotation_speed = MAX_ROTATION_SPEED;
  cfg->min_rotation_radius = MIN_ROTATION_RADIUS;
  cfg->radius_error_frm_max = RADIUS_ERROR_FRM_MAX;
  cfg->radius_max_std = RADIUS_MAX_STD;
  cfg->radius_std_error_frm_max = RADIUS_STD_ERROR_FRM_MAX;
}

void initTrackingConfigStructToDefaults(TrackingConfig *cfg)
{
  cfg->region_num_rows = REGION_NUM_ROWS;
  cfg->region_num_cols = REGION_NUM_COLS;
  cfg->region_select_hysteresis = REGION_SELECT_HYSTERESIS;
  cfg->linger_to_select_ms = LINGER_TO_SELECT_MS;
  cfg->enable_auto_bias_calibration = ENABLE_AUTO_BIAS_CALIBRATION;
  cfg->static_state_bias_ms = STATIC_STATE_BIAS_MS;
  cfg->linger_maxpixel_fraction_max = LINGER_MAXPIXEL_FRACTION_MAX;
  cfg->low_pass_filter_alpha = TRACKING_LOW_PASS_FILTER_ALPHA;
  cfg->zero_clamp_threshold = TRACKING_ZERO_CLAMP_THRESHOLD;
  cfg->zero_clamp_threshold_factor = TRACKING_ZERO_CLAMP_THRESHOLD_FACTOR;
  cfg->start_detection_threshold = TRACKING_START_DETECTION_THRESHOLD;
  cfg->end_detection_threshold = TRACKING_END_DETECTION_THRESHOLD;
  cfg->static_state_bias_delta_max = STATIC_STATE_BIAS_DELTA_MAX;
  cfg->bias_fullscale_factor_max = BIAS_FULLSCALE_FACTOR_MAX;
  cfg->track_width = TRACK_WIDTH;
  cfg->track_height = TRACK_HEIGHT;
  cfg->enable_gain_correction = ENABLE_GAIN_CORRECTION;
  cfg->gain_factor_0 = GAIN_FACTOR_0;
  cfg->gain_factor_1 = GAIN_FACTOR_1;
  cfg->gain_factor_2 = GAIN_FACTOR_2;
}

void initConfigStructToDefaults(GestureConfig *cfg)
{
  cfg->context = CONTEXT;
  cfg->horiz_swipe_min_ms = HORIZ_SWIPE_MIN_MS;
  cfg->horiz_swipe_max_ms = HORIZ_SWIPE_MAX_MS;
  cfg->vert_swipe_min_ms = VERT_SWIPE_MIN_MS;
  cfg->vert_swipe_max_ms = VERT_SWIPE_MAX_MS;
  cfg->click_min_ms = CLICK_MIN_MS;
  cfg->click_max_ms = CLICK_MAX_MS;
  cfg->delay_between_gestures_ms = DELAY_BETWEEN_GESTURES_MS;
  cfg->enable_sunlight_rejection = ENABLE_SUNLIGHT_REJECTION;
  cfg->flip_sensor_pixels = FLIP_SENSOR_PIXELS;
  cfg->pixel_data_mode = PIXEL_DATA_MODE;
  cfg->sample_period_ms = SAMPLE_PERIOD_MS;
  cfg->adc_full_scale = ADC_FULL_SCALE;
  cfg->background_filter_alpha = BACKGROUND_FILTER_ALPHA;
  cfg->low_pass_filter_alpha = LOW_PASS_FILTER_ALPHA;
  cfg->zero_clamp_threshold = ZERO_CLAMP_THRESHOLD;
  cfg->zero_clamp_threshold_factor = ZERO_CLAMP_THRESHOLD_FACTOR;
  cfg->enable_window_filter = ENABLE_WINDOW_FILTER;
  cfg->window_filter_alpha = WINDOW_FILTER_ALPHA;
  cfg->start_detection_threshold = START_DETECTION_THRESHOLD;
  cfg->end_detection_threshold = END_DETECTION_THRESHOLD;
  cfg->hold_gesture_state_n = HOLD_GESTURE_STATE_N;
  cfg->hold_rotation_state_n = HOLD_ROTATION_STATE_N;
  cfg->activation_raw_pixel_threshold = ACTIVATION_RAW_PIXEL_THRESHOLD;
  cfg->error_on_gesture_timeout = ERROR_ON_GESTURE_TIMEOUT;
  cfg->notify_on_gesture_error = NOTIFY_ON_GESTURE_ERROR;
  cfg->raw_pixel_keep_alive_enable = RAW_PIXEL_KEEP_ALIVE_ENABLE;
  cfg->raw_pixel_keep_alive_timeout_ms = RAW_PIXEL_KEEP_ALIVE_TIMEOUT_MS;
  cfg->raw_pixel_offset_keep_alive_gesture = RAW_PIXEL_OFFSET_KEEP_ALIVE_GESTURE;
  cfg->raw_pixel_offset_keep_alive_rotation = RAW_PIXEL_OFFSET_KEEP_ALIVE_ROTATION;
  cfg->force_emphasis_power = FORCE_EMPHASIS_POWER;
  cfg->min_vector_length = MIN_VECTOR_LENGTH;
  cfg->max_vector_length = MAX_VECTOR_LENGTH;
  cfg->quick_swipe_enable = QUICK_SWIPE_ENABLE;
  cfg->quick_swipe_dx_threshold = QUICK_SWIPE_DX_THRESHOLD;
  cfg->horiz_swipe_fx_threshold = HORIZ_SWIPE_FX_THRESHOLD;
  cfg->vert_swipe_fy_threshold = VERT_SWIPE_FY_THRESHOLD;
  cfg->horiz_swipe_fx_opp_reject = HORIZ_SWIPE_FX_OPP_REJECT;
  cfg->vert_swipe_fy_opp_reject = VERT_SWIPE_FY_OPP_REJECT;
  cfg->horiz_swipe_fx_to_fy_min = HORIZ_SWIPE_FX_TO_FY_MIN;
  cfg->vert_swipe_fy_to_fx_min = VERT_SWIPE_FY_TO_FX_MIN;
  cfg->max_gest_noise = MAX_GEST_NOISE;
  cfg->click_pixel_threshold = CLICK_PIXEL_THRESHOLD;
  cfg->click_fx_max = CLICK_FX_MAX;
  cfg->click_fy_max = CLICK_FY_MAX;
  cfg->click_exclude_boundary_x = CLICK_EXCLUDE_BOUNDARY_X;
  cfg->click_exclude_boundary_y = CLICK_EXCLUDE_BOUNDARY_Y;
  cfg->click_down_frames = CLICK_DOWN_FRAMES;
  cfg->click_up_frames = CLICK_UP_FRAMES;
  cfg->wave_min_length = WAVE_MIN_LENGTH;
  cfg->num_saturation_trigger_frames = NUM_SATURATION_TRIGGER_FRAMES;
  cfg->num_saturation_hold_frames = NUM_SATURATION_HOLD_FRAMES;
  cfg->saturation_neg_offset_factor = SATURATION_NEG_OFFSET_FACTOR;

  // Initialize rotation config structure
  initRotationConfigStructToDefaults(&cfg->rotationConfig);
  // Initialize tracking config strucutre
  initTrackingConfigStructToDefaults(&cfg->trackingConfig);
}
