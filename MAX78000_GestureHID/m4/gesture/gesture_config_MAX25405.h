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

  /* Paramaters for gesture configuration */
  #define CONTEXT ALL_GESTURES_ENABLE
  #define HORIZ_SWIPE_MIN_MS 120
  #define HORIZ_SWIPE_MAX_MS 625
  #define VERT_SWIPE_MIN_MS 90
  #define VERT_SWIPE_MAX_MS 625
  #define CLICK_MIN_MS 250
  #define CLICK_MAX_MS 800
  #define DELAY_BETWEEN_GESTURES_MS 100
  #define ENABLE_SUNLIGHT_REJECTION 1
  #define FLIP_SENSOR_PIXELS 0
  #define PIXEL_DATA_MODE 0
  /* WARNING: The following parameters were selected to optimize performance for the specific sensor configuration used. */
  /* They are critical algorithm parameters and changing them may drastically affect gesture performance */
  #define SAMPLE_PERIOD_MS 12.5F
  #define ADC_FULL_SCALE 8192
  #define BACKGROUND_FILTER_ALPHA 0.05F
  #define LOW_PASS_FILTER_ALPHA 1.0F
  #define ZERO_CLAMP_THRESHOLD 10
  #define ZERO_CLAMP_THRESHOLD_FACTOR 6
  #define ENABLE_WINDOW_FILTER 1
  #define WINDOW_FILTER_ALPHA 0.5F
  #define START_DETECTION_THRESHOLD 300
  #define END_DETECTION_THRESHOLD 150
  #define HOLD_GESTURE_STATE_N 5
  #define HOLD_ROTATION_STATE_N 15
  #define ACTIVATION_RAW_PIXEL_THRESHOLD -99999
  #define ERROR_ON_GESTURE_TIMEOUT 0
  #define NOTIFY_ON_GESTURE_ERROR 1
  #define RAW_PIXEL_KEEP_ALIVE_ENABLE 1
  #define RAW_PIXEL_KEEP_ALIVE_TIMEOUT_MS 2000
  #define RAW_PIXEL_OFFSET_KEEP_ALIVE_GESTURE 1500
  #define RAW_PIXEL_OFFSET_KEEP_ALIVE_ROTATION 100
  #define FORCE_EMPHASIS_POWER 1.0F
  #define MIN_VECTOR_LENGTH 0.1F
  #define MAX_VECTOR_LENGTH 3.0F
  #define QUICK_SWIPE_ENABLE 0;
  #define QUICK_SWIPE_DX_THRESHOLD 3;
  #define HORIZ_SWIPE_FX_THRESHOLD 2.0F
  #define VERT_SWIPE_FY_THRESHOLD 1.25F
  #define HORIZ_SWIPE_FX_OPP_REJECT 1
  #define VERT_SWIPE_FY_OPP_REJECT 1
  #define HORIZ_SWIPE_FX_TO_FY_MIN 2.0F
  #define VERT_SWIPE_FY_TO_FX_MIN 1.0F
  #define MAX_GEST_NOISE 6.0F
  #define CLICK_PIXEL_THRESHOLD 2000
  #define CLICK_FX_MAX 1.5F
  #define CLICK_FY_MAX 1.5F
  #define CLICK_EXCLUDE_BOUNDARY_X 2.0F
  #define CLICK_EXCLUDE_BOUNDARY_Y 1.0F
  #define CLICK_DOWN_FRAMES 5
  #define CLICK_UP_FRAMES 5
  #define WAVE_MIN_LENGTH 3
  #define NUM_SATURATION_TRIGGER_FRAMES 5
  #define NUM_SATURATION_HOLD_FRAMES 50
  #define SATURATION_NEG_OFFSET_FACTOR 2.1

  /* Paramaters for rotation configuration */
  #define ANALOG_ROTATION_FACTOR 0
  #define ROTATION_START_MIN_MS 250
  #define ROTATION_START_MAX_MS 1000
  /* WARNING: The following parameters were selected to optimize performance for the specific sensor configuration used. */
  /* They are critical algorithm parameters and changing them may drastically affect gesture performance */
  #define ROTATION_STATE_THRESHOLD 3.0F
  #define ROTATION_BACKGROUND_FILTER_ALPHA 0.05F
  #define ROTATION_FILTER_ALPHA 0.5F
  #define MAX_ROTATION_SPEED 1.57F
  #define MIN_ROTATION_RADIUS 0.7F
  #define RADIUS_ERROR_FRM_MAX 20
  #define RADIUS_MAX_STD 0.6F
  #define RADIUS_STD_ERROR_FRM_MAX 20

  /* Paramaters for tracking configuration */
  #define REGION_NUM_ROWS 1
  #define REGION_NUM_COLS 1
  #define REGION_SELECT_HYSTERESIS 0.1F
  #define LINGER_TO_SELECT_MS 1000
  #define ENABLE_AUTO_BIAS_CALIBRATION 1
  #define STATIC_STATE_BIAS_MS 2000
  /* WARNING: The following parameters were selected to optimize performance for the specific sensor configuration used. */
  /* They are critical algorithm parameters and changing them may drastically affect gesture performance */
  #define LINGER_MAXPIXEL_FRACTION_MAX 0.4F
  #define TRACKING_LOW_PASS_FILTER_ALPHA 1.0F
  #define TRACKING_ZERO_CLAMP_THRESHOLD 50
  #define TRACKING_ZERO_CLAMP_THRESHOLD_FACTOR 6
  #define TRACKING_START_DETECTION_THRESHOLD 400
  #define TRACKING_END_DETECTION_THRESHOLD 300
  #define STATIC_STATE_BIAS_DELTA_MAX 200
  #define BIAS_FULLSCALE_FACTOR_MAX 2
  #define TRACK_WIDTH 10.0F
  #define TRACK_HEIGHT 6.0F
  #define ENABLE_GAIN_CORRECTION 0
  #define GAIN_FACTOR_0 0.5;
  #define GAIN_FACTOR_1 0.75;
  #define GAIN_FACTOR_2 1.0;
