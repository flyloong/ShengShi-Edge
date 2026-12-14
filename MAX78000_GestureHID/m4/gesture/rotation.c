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

//Serial daplink(P2_1, P2_0);

#define PI 3.14159f
static const float ROTATION_GESTURE_THRESHOLD = 2.0*PI;

static float calculate_standard_deviation(const float data[], const uint32_t len);
static float calculate_coefficient_of_variation(const float data[], const uint32_t len);

static uint32_t n_min;
static uint32_t n_max;
static float analog_rotation = 0.0f;

// Number of frames use to calculate standard deviation
#define RADIUS_STD_N 20

void resetRotation()
{
  analog_rotation = 0.0f;
}

// Initialize rotation
void configRotation(const uint32_t sampleT, const RotationConfig *cfg)
{
  n_min = cfg->rotation_start_min_ms/sampleT;
  n_max = cfg->rotation_start_max_ms/sampleT;
  resetRotation();
}

/*
This function is called on every active frame to recognize rotation gestures
Parameters:
  cfg: RotationConfig struct containing user algorithm parameters
  n_sample: the sample number of this gesture event. Expects the first sample of a gesture event to be N=0 in order to initialize
  px, py: the current position of the object
  dx, dy: the current motion vector of the object
  gest_en: context mask for enabling rotation events
  state: current state machine state (set by this function)
  gest_event: gesture event, if any (set by this function)

Returns:
  current rotation value in radians
*/

float rotationManager(const RotationConfig *cfg, const uint32_t n_frame, const uint32_t n_sample, const float px, const float py, const float dx, const float dy, const uint32_t gest_en, RotationState *_state, GestureEvent *gest_event)
{
  static RotationState state = ROTATION_IDLE_STATE;
  static float rotation = 0.0f; // radians
  static float last_rotation = 0.0f;
  static float axis_rotation_x = 0.0f, axis_rotation_y =0.0f;
  //static float last_rotation_radius = 0.0f;
  static float px_accum = 0.0f, py_accum = 0.0f;
  static float min_px = SENSOR_XRES, max_px = 0.0f, min_py = SENSOR_YRES, max_py = 0.0f;
  static uint32_t min_radius_error_cnt = 0;
  static uint32_t std_error_cnt = 0;
  static uint32_t max_speed_error_count = 0;
  static float radius_last_n_array[RADIUS_STD_N];
  static float last_px = 0.0f, last_py = 0.0f;
  float xmid, ymid;

  *gest_event = GEST_NONE;

  if (n_sample == 0) {
    state = ROTATION_IDLE_STATE;
    rotation = 0.0f;
    xmid = px;
    ymid = py;
    px_accum = 0.0f;
    py_accum = 0.0f;
    min_px = SENSOR_XRES; max_px = 0; min_py = SENSOR_YRES; max_py = 0;
    min_radius_error_cnt = 0;
    std_error_cnt = 0;
    max_speed_error_count = 0;

    for(uint32_t i=0; i<RADIUS_STD_N; i++) {
        radius_last_n_array[i] = 0.0f;
      }

    *_state = ROTATION_IDLE_STATE;
    return 0.0f;
  }

  // If the last state was an error state, hold in this state until a reset (n=0)
  if (state == ROTATION_ERROR_STATE) {
    *_state = ROTATION_ERROR_STATE;
    return 0.0f;
  }

  // Calculated midpoint of motion vector position
  xmid = (last_px + px)/2.0f;
  ymid = (last_py + py)/2.0f;

  last_px = px;
  last_py = py;

  // Axis of rotation is average of COM, then locked in for each rotation once in rotation state
  px_accum += px;
  py_accum += py;
  float axis_x = state == ROTATION_ACTIVE_STATE ? axis_rotation_x : (float)px_accum / (float)n_sample;
  float axis_y = state == ROTATION_ACTIVE_STATE ? axis_rotation_y : (float)py_accum / (float)n_sample;

  float ax = (xmid-axis_x); // x component of lever vector
  float ay = (ymid-axis_y); // y component of lever vector

  if (max_px < px) max_px = px;
  if (min_px > px) min_px = px;
  if (max_py < py) max_py = py;
  if (min_py > py) min_py = py;

  float torque = ax*dy - ay*dx;
  float lever_radius = (0.01f + sqrt(ax*ax + ay*ay)) < 1.0 /*cfg->min_rotation_radius*/ ? 1.0 /*cfg->min_rotation_radius*/ : sqrt(ax*ax + ay*ay); // minimum radius, to avoid blow up when dividing below
  float torque_normalized = torque / (lever_radius*lever_radius); // torque is normalized (divide by radius) then scaled by distance (divide by radius again)

  // Avoid false rotation: standard deviation and length of turn radius
  float rx = (px-axis_x); // y component vector from axis to px.
  float ry = (py-axis_y); // y component vector from axis to px.
  float rotation_radius = (0.01f + sqrt(rx*rx + ry*ry)); // use endpoints of V for more responsive std
  radius_last_n_array[(n_sample-1)%RADIUS_STD_N] = rotation_radius;
  float radius_std = calculate_coefficient_of_variation(radius_last_n_array, RADIUS_STD_N);

  // Check for error conditions while in rotation state, exit gesture if exceeed for some number of frames
  if (state == ROTATION_ACTIVE_STATE && radius_std > cfg->radius_max_std && std_error_cnt++ > cfg->radius_std_error_frm_max) {
    state = ROTATION_ERROR_STATE;
  }
  if (state == ROTATION_ACTIVE_STATE && rotation_radius < cfg->min_rotation_radius && min_radius_error_cnt++ > cfg->radius_error_frm_max) {
    state = ROTATION_ERROR_STATE;
  }
  if (state == ROTATION_ACTIVE_STATE && abs(torque_normalized) > cfg->max_rotation_speed && max_speed_error_count++ > 5 ) {
    state = ROTATION_ERROR_STATE;
  }

  // Check for error conditions
  if (rotation_radius < cfg->min_rotation_radius) {
    torque_normalized = 0.0f;
  }

  // Check for max rotation speed while NOT in rotation state
  if (abs(torque_normalized) > cfg->max_rotation_speed) {
    torque_normalized = 0.0f;
    if (state == ROTATION_IDLE_STATE)
      rotation = 0.0f; // force_reset_of_accumulated_rotation
  }

  // Filter torque
  static float torque_filt;
  if (state == ROTATION_ACTIVE_STATE) {
    torque_filt = (1.0f - cfg->rotation_filter_alpha) * torque_filt + cfg->rotation_filter_alpha * torque_normalized;
    torque_normalized=torque_filt;
  }
  else {
    torque_filt = torque_normalized;
  }
  // Accumulate rotation
  rotation += torque_normalized;

  // Check for full rotation events
  if (state == ROTATION_ACTIVE_STATE) {
    if (abs(rotation) > ROTATION_GESTURE_THRESHOLD) {
      // Set new axis and reset min/max accounting
      axis_rotation_x = (max_px + min_px) / 2.0f;
      axis_rotation_y = (max_py + min_py) / 2.0f;
      min_px = SENSOR_XRES; max_px = 0.0f; min_py = SENSOR_YRES; max_py = 0.0f;
      // Reset error counts
      min_radius_error_cnt = 0;
      std_error_cnt = 0;
      max_speed_error_count = 0;
    }
    if (rotation > ROTATION_GESTURE_THRESHOLD) {
        if (gest_en & ROTATE_CW_ENABLE)
          *gest_event = GEST_ROTATE_CW;
        rotation = rotation - ROTATION_GESTURE_THRESHOLD;
    }
    else if (rotation < -ROTATION_GESTURE_THRESHOLD) {
        if (gest_en & ROTATE_CCW_ENABLE)
          *gest_event = GEST_ROTATE_CCW;
        rotation = rotation + ROTATION_GESTURE_THRESHOLD;
    }

    // Calculate analog rotation
    if (cfg->analog_rotation_factor) {
      if (*gest_event == GEST_ROTATE_CW || *gest_event == GEST_ROTATE_CCW)
        analog_rotation += rotation / (float)cfg->analog_rotation_factor;
      else
        analog_rotation += (rotation - last_rotation) / (float)cfg->analog_rotation_factor;
      if (analog_rotation > 2*PI)
        analog_rotation = analog_rotation - 2*PI;
      if (analog_rotation < 0)
        analog_rotation = 2*PI + analog_rotation;
    }
  }

  // Enter rotation state if enough rotation is detected
  if (state == ROTATION_IDLE_STATE && (gest_en & ROTATE_ENABLE)) {
    if (abs(rotation) > cfg->rotation_state_threshold && n_frame >= n_min && n_frame < n_max) {
      if (radius_std > cfg->radius_max_std) {
        rotation = 0.0f; // force reset of accumulated rotation
      }
      else {
        state = ROTATION_ACTIVE_STATE;
        // Set new axis and reset min/max accounting
        axis_rotation_x = axis_x;
        axis_rotation_y = axis_y;
        min_px = SENSOR_XRES; max_px = 0.0f; min_py = SENSOR_YRES; max_py = 0.0f;
        // Reset error counts
        min_radius_error_cnt = 0;
        std_error_cnt = 0;
        max_speed_error_count = 0;

        // Remove these lines if want to wait until 360 degrees to send rotation event
        {
          if (rotation > cfg->rotation_state_threshold) {
              if (gest_en & ROTATE_CW_ENABLE)
                *gest_event = GEST_ROTATE_CW;
              rotation = rotation - cfg->rotation_state_threshold;
          }
          else if (rotation < -cfg->rotation_state_threshold) {
              if (gest_en & ROTATE_CCW_ENABLE)
                *gest_event = GEST_ROTATE_CCW;
              rotation = rotation + cfg->rotation_state_threshold;
          }
        }
      }
    }
  }

  *_state = state;
  last_rotation = rotation;

  if (cfg->analog_rotation_factor)
    return analog_rotation;
  else
    return rotation;
}

static float calculate_standard_deviation(const float data[], const uint32_t len)
{
  float sum = 0.0f, mean, sumOfSquaredDifferences = 0.0f;
  for(uint32_t i=0; i<len; ++i)
    sum += data[i];
  mean = sum/len;
  for(uint32_t i=0; i<len; ++i)
    sumOfSquaredDifferences += pow(data[i] - mean, 2);
  return sqrt(sumOfSquaredDifferences/len);
}

static float calculate_coefficient_of_variation(const float data[], const uint32_t len)
{
  float sum = 0.0f, mean, sumOfSquaredDifferences = 0.0f;
  for(uint32_t i=0; i<len; ++i)
    sum += data[i];
  mean = sum/len;
  for(uint32_t i=0; i<len; ++i)
    sumOfSquaredDifferences += pow(data[i] - mean, 2);
  return sqrt(sumOfSquaredDifferences/len)/mean;
}
