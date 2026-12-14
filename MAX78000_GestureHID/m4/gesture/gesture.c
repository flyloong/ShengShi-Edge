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

#include "gesture_common.h"

// Gesture states
typedef enum {STATE_INACTIVE, GESTURE_IN_PROGRESS, ROTATION_IN_PROGRESS, GESTURE_COMPLETE} GestureState;

static uint32_t reset_flag = TRUE;

// Create a static instance of the configuration to maintain current config parameters
static GestureConfig gestCfg;

static void runDynamicGesture(const GestureConfig *cfg, int _pixels[], DynamicGestureResult *gesResult);
uint32_t check_for_saturation(const int _pixels[]);
void noiseWindow3Filter(int pixels[], const float alpha, const uint32_t reset_flag);
int findCenterOfMass(const GestureConfig *cfg, int pixels[], float background_alpha, uint32_t reset_flag, float *_cmx, float *_cmy);

// Calculated user parameters
static uint32_t horiz_swipe_min_n;
static uint32_t horiz_swipe_max_n;
static uint32_t vert_swipe_min_n;
static uint32_t vert_swipe_max_n;
static uint32_t click_min_n;
static uint32_t click_max_n;
static uint32_t rotation_start_max_n;
static uint32_t delay_between_gestures_n;
static uint32_t raw_pixel_keep_alive_timeout_n;

uint32_t event_count;

void resetGesture()
{
  reset_flag = TRUE;
  // Reset submodules also
  resetRotation();
  resetTracking();
}

// Get a copy of the config struct
void getGestureConfig(GestureConfig *_cfg)
{
  *_cfg = gestCfg;
}

// Get a pointer to the config struct
GestureConfig * getGestureConfigPtr()
{
  return &gestCfg;
}

// Copy the user's config struct to the local struct, and initialize calculated values
void configGesture(const GestureConfig *_cfg)
{
  if (!_cfg) {
    initConfigStructToDefaults(&gestCfg); // Use default configuration if pointer is NULL
  }
  else {
    gestCfg = *_cfg; // make a copy of the struct
  }

  // Initialize calculated values
  horiz_swipe_min_n = gestCfg.horiz_swipe_min_ms/gestCfg.sample_period_ms;
  horiz_swipe_max_n = gestCfg.horiz_swipe_max_ms/gestCfg.sample_period_ms;
  vert_swipe_min_n = gestCfg.vert_swipe_min_ms/gestCfg.sample_period_ms;
  vert_swipe_max_n = gestCfg.vert_swipe_max_ms/gestCfg.sample_period_ms;
  click_min_n = gestCfg.click_min_ms/gestCfg.sample_period_ms;
  click_max_n = gestCfg.click_max_ms/gestCfg.sample_period_ms;
  rotation_start_max_n = gestCfg.rotationConfig.rotation_start_max_ms/gestCfg.sample_period_ms;
  delay_between_gestures_n = gestCfg.delay_between_gestures_ms/gestCfg.sample_period_ms;
  raw_pixel_keep_alive_timeout_n = gestCfg.raw_pixel_keep_alive_timeout_ms/gestCfg.sample_period_ms;

  configRotation(gestCfg.sample_period_ms, &gestCfg.rotationConfig);
  configTracking(gestCfg.sample_period_ms, gestCfg.adc_full_scale, &gestCfg.trackingConfig);

  resetGesture();
}

void setGestureContext(const uint32_t context)
{
  gestCfg.context = context;
}

void setTrackingRegionSelection(const uint32_t cols, const uint32_t rows)
{
  gestCfg.trackingConfig.region_num_cols = cols;
  gestCfg.trackingConfig.region_num_rows = rows;
}

void setAnalogRotationFactor(const uint32_t analog_rotation_factor)
{
  gestCfg.rotationConfig.analog_rotation_factor = analog_rotation_factor;
  resetRotation();
}

void runGesture(int pixels[], GestureResult *gesResult)
{
  // Initialize result structure
  memset(gesResult, 0, sizeof(GestureResult));
  gesResult->state = STATE_INACTIVE;
  gesResult->gesture = GEST_NONE;
  gesResult->active_region_x = -1;
  gesResult->active_region_y = -1;

  // Sunlight/overrange rejection
  if (gestCfg.enable_sunlight_rejection) {
    static uint32_t hold_count = 0;
    if (check_for_saturation(pixels)) {
      gesResult->gesture = GEST_ERROR_OVERRANGE;
      resetGesture();
      hold_count = gestCfg.num_saturation_hold_frames;
      return;
    }
    if (hold_count > 0) {
      gesResult->gesture = GEST_ERROR_OVERRANGE;
      hold_count--;
      return;
    }
  }

  // Noise filter
  if (gestCfg.enable_window_filter) {
    noiseWindow3Filter(pixels, gestCfg.window_filter_alpha, reset_flag);
  }

  static int pixels_gesture[NUM_SENSOR_PIXELS];
  memcpy(pixels_gesture, pixels, sizeof(pixels_gesture));

  static int pixels_tracking[NUM_SENSOR_PIXELS];
  memcpy(pixels_tracking, pixels, sizeof(pixels_tracking));

  // Run both the dynamic and tracking modules
  DynamicGestureResult dynamicResult;
  runDynamicGesture(&gestCfg, pixels_gesture, &dynamicResult);
  // Consume the module reset only after dynamic state and filters used it.
  reset_flag = FALSE;
  TrackingResult trackResult;
  runTracking(&gestCfg.trackingConfig, pixels_tracking, &trackResult);

  // Assemble the results structure based on context

  // If any dynamic gesture is enabled
  if (gestCfg.context & (ALL_GESTURES_ENABLE | WAVE_ENABLE)) {
    gesResult->gesture = dynamicResult.gesture;
    gesResult->state = dynamicResult.state;
    gesResult->n_sample = dynamicResult.n_sample;
    gesResult->maxpixel = dynamicResult.maxpixel;
    gesResult->x = dynamicResult.x;
    gesResult->y = dynamicResult.y;
    gesResult->dx = dynamicResult.dx;
    gesResult->dy = dynamicResult.dy;
    gesResult->rotation = dynamicResult.rotation;
  }

  // If linger-to-click is enabled...
  if (gestCfg.context & LINGER_TO_CLICK_ENABLE) {
    if (trackResult.gesture == GEST_LINGER_TO_CLICK) {
      // Will override dynamic result if any
      gesResult->gesture = trackResult.gesture;
    }
    gesResult->time_to_linger_event_ms = trackResult.time_to_linger_event_ms;
  }

  // If tracking is enabled, overwrite some of the results from above, and add track/prox results
  if (gestCfg.context & TRACKING_ENABLE) {
    gesResult->maxpixel = trackResult.maxpixel; // Will override dynamic result if any
    gesResult->x = trackResult.x; // Will override dynamic result if any
    gesResult->y = trackResult.y; // Will override dynamic result if any
    gesResult->active_region_x = trackResult.active_region_x;
    gesResult->active_region_y = trackResult.active_region_y;
    gesResult->user_int = trackResult.time_to_bias_autocal_ms;

    // Only report the tracking state if all dynamic gestures are disabled
    if ((gestCfg.context & (ALL_GESTURES_ENABLE | WAVE_ENABLE)) == 0) {
      gesResult->state = trackResult.state;
    }
  }

  if (gestCfg.pixel_data_mode == 1) {
    memcpy(pixels, pixels_tracking, sizeof(pixels_tracking));
  }
  else if (gestCfg.pixel_data_mode == 2) {
    memcpy(pixels, pixels_gesture, sizeof(pixels_gesture));
  }
}

static void runDynamicGesture(const GestureConfig *cfg, int pixels[], DynamicGestureResult *gesResult)
{
  memset(gesResult, 0, sizeof(DynamicGestureResult));

  // State machine
  static GestureState state = STATE_INACTIVE;
  GestureEvent gest_event = GEST_NONE;
  uint32_t gesture_error_flag = 0;
  static uint32_t n_sample = 0, n_frame =0;
  static uint32_t hold_gesture_state_cnt = 0;
  static uint32_t delay_between_gestures_cnt = 0;

  // Position and movement vectors
  static float px=0.0f,py=0.0f;
  float dx=0.0f,dy=0.0f;
  int dz=0;
  static int pz=0;

  // Swipe variables
  static float fx, fy;
  static float fxPos, fxNeg, fyPos, fyNeg;
  static float fxNorm=0.0f, fyNorm=0.0f;
  float fxPosNorm=0.0f, fxNegNorm=0.0f, fyPosNorm=0.0f, fyNegNorm=0.0f;
  static float gestnoise=0.0f;
  static uint32_t right_count=0, left_count=0, up_count=0, down_count=0;

  // Wave gesture flag
  static uint32_t wave_gesture_flag = 0;

  // Click gesture validation
  static uint32_t click_motion_count = 0;

  // Pixel values
  static int max_pixel_during_gesture;
  static float px_max_pixel_gesture;
  static float py_max_pixel_gesture;
  static int rawPixelAtStartOfGesture = 0;

  static float rotation;

  if (reset_flag) {
    state = STATE_INACTIVE;
  }

  int rawmaxpixel = getMaxPixelValue(pixels, NUM_SENSOR_PIXELS);

  // Find the center-of-mass
  float cmx, cmy;
  float background_alpha = cfg->background_filter_alpha;
  if (state == ROTATION_IN_PROGRESS) {
    background_alpha = cfg->rotationConfig.background_filter_alpha;
  }
  int maxpixel=findCenterOfMass(cfg, pixels, background_alpha, reset_flag, &cmx, &cmy);

  delay_between_gestures_cnt = (delay_between_gestures_cnt > 0) ? delay_between_gestures_cnt-1 : 0;

  // Determine activation level
  uint32_t FovActive = 0;
  FovActive = state == STATE_INACTIVE && maxpixel > cfg->start_detection_threshold && rawmaxpixel > cfg->activation_raw_pixel_threshold && delay_between_gestures_cnt == 0;
  FovActive |= state == GESTURE_IN_PROGRESS && (maxpixel >= cfg->end_detection_threshold);
  FovActive |= state == ROTATION_IN_PROGRESS && (maxpixel >= cfg->end_detection_threshold);

  // Force FOV to stay active even if below threshold, if raw max pixel exceeds value seen at beginning of gesture plus some offset.
  // Purpose is to maintain any error state (until timeout) or maintain rotation state (until timeout) even if hand is still
  if (cfg->raw_pixel_keep_alive_enable) {
    static uint32_t rawPixelKeepAliveN = 0;
    if ((state == GESTURE_IN_PROGRESS)
      && (maxpixel < cfg->end_detection_threshold)
      && (rawmaxpixel > rawPixelAtStartOfGesture + cfg->raw_pixel_offset_keep_alive_gesture))
    {
      if (++rawPixelKeepAliveN < raw_pixel_keep_alive_timeout_n)
        FovActive = 1;
    }
    else if ((state == ROTATION_IN_PROGRESS)
      && (maxpixel < cfg->end_detection_threshold)
      && (rawmaxpixel > rawPixelAtStartOfGesture + cfg->raw_pixel_offset_keep_alive_rotation))
    {
      if (++rawPixelKeepAliveN < raw_pixel_keep_alive_timeout_n)
        FovActive = 1;
    }
    else {
      rawPixelKeepAliveN = 0; // Reset the count
    }
  }

  n_frame++;

  if (FovActive) {
    if (state == STATE_INACTIVE) {
      // This is first frame of gesture, initialize tracking variables
      state = GESTURE_IN_PROGRESS;
      gesture_error_flag = 0;
      n_sample = n_frame = 0;
      px = cmx;
      py = cmy;
      pz = rawmaxpixel;
      max_pixel_during_gesture = -9999;
      px_max_pixel_gesture = py_max_pixel_gesture = 0.0f;
      fx = fy = 0.0f;
      fxPos = fxNeg = fyPos = fyNeg = 0.0f;
      gestnoise = 0.0f;
      rawPixelAtStartOfGesture = rawmaxpixel;
      click_motion_count = 0;
      right_count = left_count = down_count = up_count = 0;
      wave_gesture_flag = 0;
      event_count++;
    }
    else if (state == GESTURE_IN_PROGRESS || state == ROTATION_IN_PROGRESS) {
      n_sample++;
      dx = cmx-px;
      dy = cmy-py;
      dz = rawmaxpixel - pz; // positive dz -> approaching sensor
      px = cmx;
      py = cmy;
      pz = rawmaxpixel;
      if (max_pixel_during_gesture < maxpixel) {
        max_pixel_during_gesture = maxpixel;
        px_max_pixel_gesture = px;
        py_max_pixel_gesture = py;
      }

      // Calculate vector noise
      {
        static float dx_last=0.0f, dy_last=0.0f;
        if (n_sample >= 2) { // 3rd sample
          static float last_vac = 0.0f;
          static float last_emphasis = 0.0f;
          if (dx != 0.0f && dx_last !=0.0f) {
            float dot = (dx*dx_last + dy*dy_last) / sqrt(dx_last*dx_last+dy_last*dy_last) / sqrt(dx*dx+dy*dy);
            float vect_angle_change = 1.0f - dot; // range (0,2)
            float cross = (dx_last*dy - dx*dy_last);
            if (cross < 0) { // sin is negative
              vect_angle_change *= -1.0;
            }
            float emphasis = pow((float)maxpixel,cfg->force_emphasis_power);
            if (n_sample >= 3) { // 4th sample
              // find derivative
              float d1 = vect_angle_change - last_vac;
              if (abs(d1) < 0.1)
                d1 = 0.0f;
              // weight by average of last two vector weights
              gestnoise += abs(d1) * (emphasis + last_emphasis)/2.0f;
            }
            last_vac = vect_angle_change;
            last_emphasis = emphasis;
          }
        }
        dx_last = dx;
        dy_last = dy;
      }

      // Check for min and max vectors
      if (state == GESTURE_IN_PROGRESS) {
        float vector_length = sqrt(dx*dx+dy*dy);
        if (vector_length < cfg->min_vector_length || vector_length > cfg->max_vector_length) {
          dx = dy = 0;
        }
      }

      // Accumulate weighted vectors
      float forceX = dx * pow((float)maxpixel,cfg->force_emphasis_power);
      float forceY = dy * pow((float)maxpixel,cfg->force_emphasis_power);
      fx += forceX;
      fy += forceY;

      // Determine motion in particular directions
      if (dx > 0.0f) {
        fxPos+=forceX;
        right_count++;
      }
      else if (dx < 0.0f) {
        fxNeg-=forceX;
        left_count++;
      }
      if (dy > 0.0f) {
        fyPos+=forceY;
        down_count++;
      }
      else if (dy < 0.0f) {
        fyNeg-=forceY;
        up_count++;
      }

      // Check for wave
      if (cfg->context & WAVE_ENABLE) {
        static uint8_t wave_state = 0;
        static float dxAccum = 0.0f;
        static float dxAccumLast = 0.0f;
        if (n_sample == 1) {
          wave_state = 0;
          dxAccum = 0.0f;
          dxAccumLast = 0.0f;
        }
        dxAccum += dx;
        if (wave_state == 0 && dxAccum > cfg->wave_min_length) {
          wave_state = 1;
        }
        if (wave_state == 1 && dx < 0.0) { // change of direction
          wave_state = 2;
          dxAccumLast = dxAccum;
        }
        if (wave_state == 2 && (dxAccum - dxAccumLast < -1 * cfg->wave_min_length)) {
          wave_state = 3;
        }
        if (wave_state == 3 && dx > 0.0) {
          wave_state = 4;
          dxAccumLast = dxAccum;
        }
        if (wave_state == 4 && (dxAccum - dxAccumLast > cfg->wave_min_length)) {
          wave_gesture_flag = 1;
        }
      }

      // Determine click motion
      if (click_motion_count < cfg->click_down_frames) {
        if (dz > 0) {
          click_motion_count++;
        }
        else {
          click_motion_count = 0;
        }
      }
      else if (click_motion_count >= cfg->click_down_frames
            && click_motion_count < cfg->click_down_frames + cfg->click_up_frames)
      {
        if (dz < 0) {
          click_motion_count++;
        }
        else {
          click_motion_count = cfg->click_down_frames; // reset count
        }
      }
    }

    // Rotation
    {
      RotationState rotation_state;
      GestureEvent rotation_event;
      rotation = rotationManager(&cfg->rotationConfig, n_frame, n_sample, px, py, dx, dy, cfg->context, &rotation_state, &rotation_event);
      if (rotation_event == GEST_ROTATE_CW || rotation_event == GEST_ROTATE_CCW) {
        gest_event = rotation_event;
      }
      // Transition from gesture state to rotation state
      if (state == GESTURE_IN_PROGRESS && rotation_state == ROTATION_ACTIVE_STATE) {
        if (gestnoise / pow(max_pixel_during_gesture,cfg->force_emphasis_power) > cfg->max_gest_noise) {
          gesture_error_flag = 1;
        }
        else {
          state = ROTATION_IN_PROGRESS;
        }
      }
      if (state == ROTATION_IN_PROGRESS && rotation_state == ROTATION_ERROR_STATE) {
         state = STATE_INACTIVE; // Exit this gesture and allow a new gesture to start immediately.
      }
    }

    // Check if exceeded max samples for all gestures. If so, issue an error event
    if (state == GESTURE_IN_PROGRESS
      && n_frame >= horiz_swipe_max_n
      && n_frame >= vert_swipe_max_n
      && n_frame >= click_max_n
      && n_frame >= rotation_start_max_n)
    {
      gesture_error_flag = 1;
    }

    if (gesture_error_flag == 1 && wave_gesture_flag != 1) {
      if (cfg->error_on_gesture_timeout) {
        gest_event = GEST_ERROR;        // Throw error on every active frame
        rotation = 0.0f;                // Don't allow partial rotation during disable
        px = -1.0f;
        py = -1.0f*DY_PIXEL_SCALE;      // Compensate for scaling below, so get -1 output
      }
      else {
        state = GESTURE_COMPLETE; // Complete this gesture event and evaluate gesture
      }
    }

    // Reset hysteresis sample countdown.
    hold_gesture_state_cnt = (state == ROTATION_IN_PROGRESS ? cfg->hold_rotation_state_n : cfg->hold_gesture_state_n);
  }
  else if (state == GESTURE_IN_PROGRESS || state == ROTATION_IN_PROGRESS) {
    // Not above detection threshold. Count down the hysteresis sample counter
    if (hold_gesture_state_cnt == 0) {
      // Complete the state when the countdown finishes
      if (state == GESTURE_IN_PROGRESS)
          state = GESTURE_COMPLETE;
      if (state == ROTATION_IN_PROGRESS)
          state = STATE_INACTIVE;
    }
    if (hold_gesture_state_cnt > 0) {
      hold_gesture_state_cnt--;
    }
  }

  // Check for quick swipes
  if (cfg->quick_swipe_enable && state == GESTURE_IN_PROGRESS &&
    ((cfg->context == SWIPE_RIGHT_ENABLE) |
    (cfg->context == SWIPE_LEFT_ENABLE) |
    (cfg->context == (SWIPE_RIGHT_ENABLE | SWIPE_LEFT_ENABLE)))) {
    static float dxAccum = 0.0f;
    if (n_sample == 1) {
      dxAccum = 0.0f;
    }
    if (FovActive) {
      dxAccum += dx;
    }
    if ((cfg->context & SWIPE_RIGHT_ENABLE) && (dxAccum > cfg->quick_swipe_dx_threshold) && (dx <= 0.0f)) {
      state = STATE_INACTIVE;
      gest_event = GEST_SWIPE_RIGHT;
      dxAccum = 0.0f;
    }
    if ((cfg->context & SWIPE_LEFT_ENABLE) && (dxAccum < -1 * cfg->quick_swipe_dx_threshold) && (dx >= 0.0f)) {
      state = STATE_INACTIVE;
      gest_event = GEST_SWIPE_LEFT;
      dxAccum = 0.0f;
    }
  }

  // Gesture event has completed, check for swipe and click gestures
  if (state == GESTURE_COMPLETE) {
    // Normalize movement forces. Add a small value to avoid divide-by-zero
    float normFactor = pow(max_pixel_during_gesture,cfg->force_emphasis_power);
    fxNorm = fx/normFactor + 0.0001;
    fyNorm = fy/normFactor + 0.0001;
    fxPosNorm = fxPos/normFactor + 0.0001;
    fxNegNorm = fxNeg/normFactor + 0.0001;
    fyPosNorm = fyPos/normFactor + 0.0001;
    fyNegNorm = fyNeg/normFactor + 0.0001;

    // Check for swipes
    uint32_t swipecount = 0;

    if (cfg->context & SWIPE_RIGHT_ENABLE) {
      if (fxPosNorm > cfg->horiz_swipe_fx_threshold
        && fxNegNorm < cfg->horiz_swipe_fx_opp_reject
        && abs(fxNorm/fyNorm) > cfg->horiz_swipe_fx_to_fy_min
        && right_count >= horiz_swipe_min_n
        && right_count <= horiz_swipe_max_n)
      {
        gest_event = GEST_SWIPE_RIGHT;
        swipecount++;
      }
    }
    if (cfg->context & SWIPE_LEFT_ENABLE)
    {
      if (fxNegNorm > cfg->horiz_swipe_fx_threshold
        && fxPosNorm < cfg->horiz_swipe_fx_opp_reject
        && abs(fxNorm/fyNorm) > cfg->horiz_swipe_fx_to_fy_min
        && left_count >= horiz_swipe_min_n
        && left_count <= horiz_swipe_max_n)
      {
        gest_event = GEST_SWIPE_LEFT;
        swipecount++;
      }
    }
    if (cfg->context & SWIPE_DOWN_ENABLE)
    {
      if (fyPosNorm > cfg->vert_swipe_fy_threshold
        && fyNegNorm < cfg->vert_swipe_fy_opp_reject
        && abs(fyNorm/fxNorm) > cfg->vert_swipe_fy_to_fx_min
        && down_count >= vert_swipe_min_n
        && down_count <= vert_swipe_max_n)
      {
        gest_event = GEST_SWIPE_DOWN;
        swipecount++;
      }
    }
    if (cfg->context & SWIPE_UP_ENABLE)
    {
      if (fyNegNorm > cfg->vert_swipe_fy_threshold
        && fyPosNorm < cfg->vert_swipe_fy_opp_reject
        && abs(fyNorm/fxNorm) > cfg->vert_swipe_fy_to_fx_min
        && up_count >= vert_swipe_min_n
        && up_count <= vert_swipe_max_n)
      {
        gest_event = GEST_SWIPE_UP;
        swipecount++;
      }
    }
    if (swipecount > 1) {
      gest_event = GEST_NONE;
    }

    // Check for excessive noise on swipes
    float gestnoise_normalized = gestnoise/normFactor;
    if (gestnoise_normalized > cfg->max_gest_noise) {
      gest_event = GEST_NONE;
    }

    // Check for click. Note that a click can overwrite errors above.
    if (cfg->context & CLICK_ENABLE) {
      if (swipecount == 0
        && click_motion_count == cfg->click_down_frames + cfg->click_up_frames
        && n_frame >= click_min_n
        && n_frame <= click_max_n
        && max_pixel_during_gesture > cfg->click_pixel_threshold
        && fxPosNorm < cfg->click_fx_max
        && fxNegNorm < cfg->click_fx_max
        && fyPosNorm < cfg->click_fy_max
        && fyNegNorm < cfg->click_fy_max
        && px_max_pixel_gesture > cfg->click_exclude_boundary_x
        && px_max_pixel_gesture < SENSOR_XRES - cfg->click_exclude_boundary_x - 1
        && py_max_pixel_gesture > cfg->click_exclude_boundary_y * DY_PIXEL_SCALE
        && py_max_pixel_gesture < SENSOR_YRES*DY_PIXEL_SCALE - cfg->click_exclude_boundary_y - 1)
      {
        gest_event = GEST_CLICK;
      }
    }

    // Check for wave. Note that a wave can overwrite errors above.
    if (cfg->context & WAVE_ENABLE) {
      if (wave_gesture_flag) {
        gest_event = GEST_WAVE;
      }
    }

    // Error flag will nullify ANY gesture result
    if (gesture_error_flag) {
      gest_event = GEST_NONE;
    }

    // Issue an ERROR event if no gesture was classified
    if (gest_event == GEST_NONE && cfg->notify_on_gesture_error) {
      gest_event = GEST_ERROR;
    }

    state = STATE_INACTIVE; // Gesture completed, reset state machine
    delay_between_gestures_cnt = delay_between_gestures_n;
  }

  gesResult->gesture = gest_event;
  gesResult->state = state;
  gesResult->n_sample = n_sample;
  gesResult->maxpixel = maxpixel; //rawmaxpixel;
  gesResult->x = ((state == GESTURE_IN_PROGRESS && hold_gesture_state_cnt == cfg->hold_gesture_state_n) || (state == ROTATION_IN_PROGRESS && hold_gesture_state_cnt == cfg->hold_rotation_state_n) ? px : -1.00);
  gesResult->y = ((state == GESTURE_IN_PROGRESS && hold_gesture_state_cnt == cfg->hold_gesture_state_n) || (state == ROTATION_IN_PROGRESS && hold_gesture_state_cnt == cfg->hold_rotation_state_n) ? py/DY_PIXEL_SCALE : -1.00);
  gesResult->dx = fxNorm;
  gesResult->dy = fyNorm;
  gesResult->rotation = state == ROTATION_IN_PROGRESS ? rotation : 0.0f;
}

// Saturation / overrange rejection. This function returns a 1 if saturation is detected
uint32_t check_for_saturation(const int _pixels[])
{
  static uint32_t saturation_event_count[NUM_SENSOR_PIXELS];
  for(uint32_t i=0; i<NUM_SENSOR_PIXELS; i++) {
    // Possible overrange events, but could be valid values so must get N consecutive of these
    if (_pixels[i] == 0 || _pixels[i] == gestCfg.adc_full_scale) {
      saturation_event_count[i]++; // Increment zero event count on this pixel
    }
    // Check for large negative offset
    else if (_pixels[i] < -1*(int)gestCfg.adc_full_scale/gestCfg.saturation_neg_offset_factor) {
      saturation_event_count[i] = gestCfg.num_saturation_trigger_frames; // because large negative offset is certainly an indication of overrange
    }
    else {
      saturation_event_count[i] = 0; // Reset counter for this pixel
    }
  }
  for(uint32_t i=0; i<NUM_SENSOR_PIXELS; i++) {
    // Check if enough consecutive frames with this pixel flagged
    if (saturation_event_count[i] >= gestCfg.num_saturation_trigger_frames) {
      return 1;
    }
  }
  return 0;
}

void noiseWindow3Filter(int pixels[], const float alpha, const uint32_t reset_flag)
{
  static int nwin[3][NUM_SENSOR_PIXELS];
  if (reset_flag) {
    for(uint32_t i=0; i<NUM_SENSOR_PIXELS; i++) {
      nwin[0][i] = pixels[i]; // clear the filter
      nwin[1][i] = pixels[i]; // clear the filter
      nwin[2][i] = pixels[i]; // clear the filter
    }
  }
  else {
    for (uint32_t i=0; i<NUM_SENSOR_PIXELS; i++) {
      nwin[0][i] = nwin[1][i];
      nwin[1][i] = nwin[2][i];
      nwin[2][i] = pixels[i];
      pixels[i] = alpha * nwin[1][i] + (1-alpha)*(nwin[0][i] + nwin[2][i])/2;
    }
  }
}

// Find the center-of-mass, return maxpixel after background subtraction
int findCenterOfMass(const GestureConfig *cfg, int pixels[], float background_alpha, uint32_t reset_flag, float *_cmx, float *_cmy)
{
  // Static background subtraction
  {
    static float foreground_pixels[NUM_SENSOR_PIXELS], background_pixels[NUM_SENSOR_PIXELS];
    if (reset_flag) {
      for(uint32_t i=0; i<NUM_SENSOR_PIXELS; i++) {
        foreground_pixels[i] = pixels[i]; // clear the filter
        background_pixels[i] = pixels[i]; // clear the filter
      }
    }
    subtractBackground(pixels, foreground_pixels, background_pixels, NUM_SENSOR_PIXELS, cfg->low_pass_filter_alpha, background_alpha);
  }


  // Find post-filter max pixel
  int maxpixel=getMaxPixelValue(pixels, NUM_SENSOR_PIXELS);

  float cmx,cmy;
  {
    #if INTERP_FACTOR == 1
      int *interp_pixels;
      interp_pixels = pixels;
    #else
      static int interp_pixels[NUM_INTERP_PIXELS];
      interpn(pixels, interp_pixels, SENSOR_XRES, SENSOR_YRES, INTERP_FACTOR);
    #endif

    // Thresholding
    zeroPixelsBelowThreshold(interp_pixels,NUM_INTERP_PIXELS,(int)(maxpixel/cfg->zero_clamp_threshold_factor)); // zero out pixels below some percent of peak
    zeroPixelsBelowThreshold(interp_pixels,NUM_INTERP_PIXELS,cfg->zero_clamp_threshold); // and also zero out below fixed threshold

    // Center of mass
    int totalmass=0;
    static float lastcmx=0, lastcmy=0;
    if (maxpixel >= cfg->end_detection_threshold) {
      calcCenterOfMass(interp_pixels, INTERP_XRES, INTERP_YRES, &cmx, &cmy, &totalmass); // Only calculate COM if there is a pixel above the noise (avoid divide-by-zero)
      cmx = cmx/INTERP_FACTOR;
      cmy = cmy/INTERP_FACTOR * DY_PIXEL_SCALE; // scale y so it has same unit dimension as x
    }
    else {
      cmx=lastcmx;
      cmy=lastcmy;
      totalmass = 0;
    }
    lastcmx = cmx;
    lastcmy = cmy;
  }
  *_cmx = cmx;
  *_cmy = cmy;
  return maxpixel;
}
