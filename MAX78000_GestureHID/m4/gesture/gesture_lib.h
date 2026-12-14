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

#ifndef GESTURE_LIB_H_INCLUDED
#define GESTURE_LIB_H_INCLUDED

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/*
* Gesture events that are reported by the gesture algorithm
*/
typedef enum {
	GEST_NONE,
	GEST_CLICK,
	GEST_ROTATE_CW,
	GEST_ROTATE_CCW,
	GEST_SWIPE_LEFT,
	GEST_SWIPE_RIGHT,
	GEST_SWIPE_UP,
	GEST_SWIPE_DOWN,
	GEST_RESERVED,
	GEST_WAVE,
	GEST_LINGER_TO_CLICK,
	GEST_ERROR_OVERRANGE,
	GEST_ERROR,
	GEST_DOUBLE_CLICK  // Application event made from two air-click detections.
} GestureEvent;

/*
* Gesture context.
* Mask values to be used by the application to set the gesture context variable,
* to enable or disable specific gestures and modes.
* Note that these mask values can be OR'd to enable multiple gestures
*/
enum GestureContextMask {
	CLICK_ENABLE = 0x01,
	ROTATE_CW_ENABLE = 0x02,
	ROTATE_CCW_ENABLE = 0x04,
	ROTATE_ENABLE = 0x06,
	SWIPE_LEFT_ENABLE = 0x08,
	SWIPE_RIGHT_ENABLE = 0x10,
	SWIPE_UP_ENABLE = 0x20,
	SWIPE_DOWN_ENABLE = 0x40,
	HORIZONTAL_SWIPES_ENABLE = 0x18,
	VERTICAL_SWIPES_ENABLE = 0x60,
 	SWIPE_ENABLE = 0x78,
	ALL_GESTURES_ENABLE = 0x7F,        // Enable all dynamic gestures
	TRACKING_ENABLE = 0x80,            // Enable tracking mode. Enables static object position and region selection
	LINGER_TO_CLICK_ENABLE = 0x100,    // Requires TRACKING_ENABLE is set. Disables dynamic gestures.
	WAVE_ENABLE = 0x1000
};

/*
* Structure to store gesture results.
* Structure values are populated by the gesture algorithm on every frame.
*/
typedef struct {
	GestureEvent gesture;        // Gesture event reported for this processed frame
	uint32_t state;              // 0: inactive; 1: object detected; 2: rotation in progress
	uint32_t n_sample;           // The current sample number of the gesture in progress
	int maxpixel;                // Maximum pixel value for this frame
	float x;                     // Object x-position. Only accurate if TRACKING_ENABLE mask is set.
	float y;                     // Object y-position. Only accurate if TRACKING_ENABLE mask is set.
	float rotation;              // Current rotation value of gesture, in radians
	int active_region_x;         // Active x-region (column) when in tracking mode; -1 indicates no region is active
	int active_region_y;         // Active y-region (row) when in tracking mode; -1 indicates no region is active
	uint32_t time_to_linger_event_ms; // Time remaining until a linger event (if LINGER_TO_SELECT is enabled) in milliseconds
	float dx;                    // Horizontal traversal of object during a dynamic gesture
	float dy;                    // Vertical traversal of object during a dynamic gesture
	float user_float;            // Placeholder for development
	int user_int;                // Placeholder for development
} GestureResult;

/*
* Structure for configuration parameters that apply to rotation.
* An instance of this structure is a member of the GestureConfig stucture.
*/
typedef struct {
	/* User parameters */
	uint32_t analog_rotation_factor;        // Set the analog rotation gear ratio. Set to 0 to disable analog rotation
	uint32_t rotation_start_min_ms;         // Minimum time (milliseconds) before a rotation can begin
	uint32_t rotation_start_max_ms;         // Maximum time (milliseconds) to begin a rotation
	/* Development parameters */
	/* WARNING: The following parameters were selected to optimize performance for the specific sensor configuration used. */
	/* They are critical algorithm parameters and changing them may drastically affect gesture performance */
	float rotation_state_threshold;         // Amount of rotation (radians) required to enter rotation state
	float background_filter_alpha;          // Smoothing factor for dynamic background cancellation. Larger value results in more aggressive high pass filtering
	float rotation_filter_alpha;            // Smoothing factor of exponential smoothing filter applied to calculated rotation
	float max_rotation_speed;               // Maximum speed of rotation gesture (radians per frame)
	float min_rotation_radius;              // Minimum radius for rotation gesture. Units are pixels
	uint32_t radius_error_frm_max;          // Exit rotation state after this number of consecutive frames below minimum radius
	float radius_max_std;                   // Max standard deviation allowed for radius of rotation during rotation gesture
	uint32_t radius_std_error_frm_max;      // Number of consecutive frames of rotation standard dev error before exiting rotation state
} RotationConfig;

/*
* Structure for configuration parameters that apply to tracking mode, region selection, and linger-to-click.
* An instance of this structure is a member of the GestureConfig stucture.
*/
typedef struct {
	/* User parameters */
	uint32_t region_num_rows;               // The number of rows to divide the frame for region selection
	uint32_t region_num_cols;               // The number of columns to divide the frame for region selection
	float region_select_hysteresis;         // Hysteresis when moving from region to region, units are pixels
	uint32_t linger_to_select_ms;           // Time hand must be static to trigger a linger-to-select event (milliseconds)
	uint32_t enable_auto_bias_calibration;  // Enable automatic bias calibration
	uint32_t static_state_bias_ms;          // How many milliseconds of static condition before performing an automoatic bias calibration
	/* Development parameters */
	/* WARNING: The following parameters were selected to optimize performance for the specific sensor configuration used. */
	/* They are critical algorithm parameters and changing them may drastically affect gesture performance */
	float linger_maxpixel_fraction_max;     // Defines fraction*maxpixel threshold to be considered static for linger-to-click event
	float low_pass_filter_alpha;            // Smoothing factor for low pass filter. The lower the value, the more low pass filtering
	int zero_clamp_threshold;               // Any pixel below this value is clamped to zero. Must be less than detection thresholds
	float zero_clamp_threshold_factor;   // Any pixel below maxpixel divided by this factor is clamped to zero. This is to reduce optical clutter and background noise
	int start_detection_threshold;           // Pixel activation (bias corrected) to start gesture tracking
	int end_detection_threshold;      // Pixel activation (bias corrected) to stop gesture tracking
	uint32_t static_state_bias_delta_max;   // Max current pixel to reference delta to be considered static state for bias calibration
	uint32_t bias_fullscale_factor_max;     // Only calibrate if raw pixel range below this factor of ADC FS
	float track_width;                      // Width (in pixels) of sensor array over which to scale tracking cursor (thereby ignoring edge pixels)
	float track_height;                     // Height (in pixels) of sensor array over which to scale tracking cursor (thereby ignoring edge pixels)
	uint32_t enable_gain_correction;        // Enable pixel gain correction
	float gain_factor_0; 										// Inner gain factor
	float gain_factor_1; 										// Mid gain factor
	float gain_factor_2;										// Outer gain factor
} TrackingConfig;

/*
* Struture for gesture configuration parameters
* An instance of this structure can be modified by the application and passed to the configGesture function
*/
typedef struct {
	/* User parameters */
	uint32_t context;                         // Gesture context mask. Enables / disables specific gestures and modes
	uint32_t horiz_swipe_min_ms;              // Minimum duration of a horizontal swipe gesture (milliseconds)
	uint32_t horiz_swipe_max_ms;              // Maximum duration of a horizontal swipe gesture (milliseconds)
	uint32_t vert_swipe_min_ms;               // Minimum duration of a vertical swipe gesture (milliseconds)
	uint32_t vert_swipe_max_ms;               // Maximum duration of a vertical swipe gesture (milliseconds)
	uint32_t click_min_ms;                    // Minimum duration of a click gesture (milliseconds)
	uint32_t click_max_ms;                    // Maximum duration of a click gesture (milliseconds)
	uint32_t delay_between_gestures_ms;       // Wait time between end of gesture and start of new gesture (milliseconds)
	uint32_t enable_sunlight_rejection;       // Enable sunlight rejection
	uint32_t flip_sensor_pixels;              // Set true to if device is mounted upside-down
	uint32_t pixel_data_mode;									// Set to 0 for raw data, 1 for bias-compensated pixels, 2 for background subtracted (gesture) pixels
	/* Development parameters */
	/* WARNING: The following parameters were selected to optimize performance for the specific sensor configuration used. */
	/* They are critical algorithm parameters and changing them may drastically affect gesture performance */
	float sample_period_ms;                   // Sample period of sensor in milliseconds
	uint32_t adc_full_scale;                  // ADC full scale of sensor for current register configuration
	float background_filter_alpha;            // Smoothing factor for dynamic background cancellation. Larger value results in more aggressive high pass filtering
	float low_pass_filter_alpha;              // Smoothing factor for low pass filter. Set to 1 for no filtering
	int zero_clamp_threshold;                 // Any pixel below this value (background corrected) is clamped to zero. Must be less than detection thresholds
	float zero_clamp_threshold_factor;     		// Any pixel below maxpixel/x is clamped to zero. This is to reduce optical clutter and background noise
	uint32_t enable_window_filter;
	float window_filter_alpha;
	int start_detection_threshold;            // Pixel activation level (background corrected) to start gesture tracking
	int end_detection_threshold;              // Pixel threshold (background corrected) to end gesture tracking
	uint32_t hold_gesture_state_n;            // Frames to stay in gesture state when object has gone below threshold
	uint32_t hold_rotation_state_n;           // Frames to stay in rotation state when below threshold; allows remaining in rotation mode when changing direction
	int activation_raw_pixel_threshold;       // Only activate tracking once raw pixel threshold is exceeded. Large negative number disables
	uint32_t error_on_gesture_timeout;        // Behavior on exceeding maximum gesture duration: if true, set error state but continue event; if false, end event and evaluate gesture
	uint32_t notify_on_gesture_error;         // Send the GEST_ERROR event when a gesture error occurs
	uint32_t raw_pixel_keep_alive_enable;     // Enable raw pixel keep-alive to maintain error or rotation state even if hand is still
	uint32_t raw_pixel_keep_alive_timeout_ms; // Set timeout for raw pixel keep-alive
	int raw_pixel_offset_keep_alive_gesture;  // Offset to raw pixel value at start of gesture to stay in gesture mode
	int raw_pixel_offset_keep_alive_rotation; // Offset to raw pixel value at start of gesture to stay in rotation mode
	float force_emphasis_power;               // Lateral vector relative proximity weighting factor
	float min_vector_length; 									// Minimum allowed length of a vector in gesture mode
	float max_vector_length;									// Maximum allowed length of a vector in gesture mode
	uint32_t quick_swipe_enable;							// Enable quick swipes (horizontal)
	float quick_swipe_dx_threshold;						// Threshold to trigger quick swipes
	float horiz_swipe_fx_threshold;           // Threshold to detect a horizontal swipe
	float vert_swipe_fy_threshold;            // Threshold to detect a vertical swipe
	float horiz_swipe_fx_opp_reject;					// Maximum horizontal motion in opposing direction allowed
	float vert_swipe_fy_opp_reject;						// Maximum horizontal motion in opposing direction allowed
	float horiz_swipe_fx_to_fy_min;           // Minimum ratio of horizontal to vertical motion for a valid horizontal swipe
	float vert_swipe_fy_to_fx_min;            // Minimum ratio of vertical to horizontal motion for valid vertical swipe
	float max_gest_noise;                     // Measure of non-straightness or shakiness of swipe. Reject if above this threshold. Set to 9999 to disable
	int click_pixel_threshold;                // Pixel threshold (background corrected) that must be exceeded for a click
	float click_fx_max;                       // Maximum horizontal motion for a valid click gesture
	float click_fy_max;                       // Maximum vertical motion for a valid click gesture
	float click_exclude_boundary_x;           // Reject click gestures on the x boundaries (units are pixels)
	float click_exclude_boundary_y;           // Reject click gestures on the y boundaries (units are pixels)
	uint32_t click_down_frames;               // Number of consecutive frames of movement toward sensor to register a click down
	uint32_t click_up_frames;                 // Number of consecutive frames of movement away from sensor, to register a click up and complete click gesture
	float wave_min_length;										// Minimum length of wave gesture
	uint32_t num_saturation_trigger_frames;   // Number of saturation frames that must occur before a saturation event is triggered
	uint32_t num_saturation_hold_frames;      // Number of frames to wait for system to recover after saturation event before restarting processing
  float saturation_neg_offset_factor;				// Factor to trigger saturation event = ADC_FULL_SCALE / neg_offset_factor
	/* Instances of rotation and tracking configuration structs */
	RotationConfig rotationConfig;
	TrackingConfig trackingConfig;
} GestureConfig;


/**
* This function obtains a copy of the GestureConfig structure.
* Obtain a copy in order to modify parameters and then pass the struct back using configGesture.
*
* Parameters
* cfg: A pointer to a GestureConfig structure
*
* Return Value
* None
*/
void getGestureConfig(GestureConfig *_cfg);

/**
* This function obtains a pointer to the GestureConfig structure.
* Obtain a pointer to use the VALUE of specific parameter. Parameters should never be SET directly using the pointer
* to the Config struct. Instead use getGestureConfig() above.
*
* Parameters
* none
*
* Return Value
* cfg: A pointer to the GestureConfig structure contained in the gesture library
*/

GestureConfig * getGestureConfigPtr();


/**
* This function initializes the gesture algorithm with the parameters defined in the GestureConfig structure.
*
* Parameters
* cfg: A pointer to the GestureConfig structure. If the pointer is NULL, the algorithm will be configured with default values.
*
* Return Value
* None
*/
void configGesture(const GestureConfig *cfg);


/**
* This function initializes an instance of a GestureConfig structure to the default values.
* After calling this function, the structure instance can then be modified selectively by the application
* and passed into the configGesture function to implement a custom configuration.
*
* Parameters
* cfg: A pointer to the GestureConfig structure
*
* Return Value
* None
*/
void initConfigStructToDefaults(GestureConfig *cfg);


/**
* This function executes the algorithm for a single frame. This function should be called for every sample period of the sensor.
*
* Parameters
* pixels:    An integer array of sensor pixel data; length is determined by the sensor resolution defined in gesture_common.h
* gesResult: A pointer to a GestureResult struct instance; this instance will be populated with results by the algorithm.
*
* Return Value
* None
*/
void runGesture(int pixels[], GestureResult *gesResult);


/**
* The following functions set parameters of an already initialized gesture algorithm.
* These are parameters that the application may need to update real-time duruing operation.
* These functions can be called at any time after initialization, including while the algorithm is running.
*
* Parameters: refer to configuration structs for descriptions of parameters
*
* Return Value
* None
*/
void setGestureContext(const uint32_t context);
void setTrackingRegionSelection(const uint32_t region_num_cols, const uint32_t region_num_rows);
void setAnalogRotationFactor(const uint32_t analog_rotation_factor);


/**
* This function resets the gesture algorithm by resetting the state machine and clearing filters.
* Note that the initialization parameters are not changed
*
* Parameters
* None
*
* Return Value
* None
*/
void resetGesture();


/**
* This function forces a tracking mode calibration.
* Note that the calibration only applies to tracking mode (region selection and linger to click); it is not used
* for dynamic gesture mode.
*
* Parameters
* None
*
* Return Value
* None
*/
void forceTrackingCalibration();

#ifdef __cplusplus
} // extern "C"
#endif

#endif
