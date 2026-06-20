/*
 *  Copyright (c) 2014 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 *
 *  AIMD码率控制 (Additive Increase Multiplicative Decrease)
 *
 *  核心思想:
 *  - 当网络畅通时，加法增加码率(稳步提升利用率)
 *  - 当检测到拥塞时，乘法减少码率(快速释放缓冲)
 *
 *  速率控制状态 (RateControlState):
 *  - kRcHold: 保持状态 - 维持当前码率，让队列排空
 *  - kRcIncrease: 增加状态 - 稳步提升码率
 *  - kRcDecrease: 减少状态 - 检测到拥塞，快速降低码率
 *
 *  速率控制区域 (RateControlRegion):
 *  - kBwNormal: 正常区域
 *  - kBwRelaxed: 宽松区域 (延迟低，无拥塞)
 *  - kBwStressed: 紧张区域 (高延迟，可能拥塞)
 *
 *  工作流程:
 *  1. 接收来自OveruseDetector的状态
 *  2. 根据状态和当前码率决定如何调整
 *  3. 增加时根据区域选择加法或乘法增长
 *  4. 减少时将码率设为略低于当前接收码率
 */

#ifndef WEBRTC_MODULES_REMOTE_BITRATE_ESTIMATOR_AIMD_RATE_CONTROL_H_
#define WEBRTC_MODULES_REMOTE_BITRATE_ESTIMATOR_AIMD_RATE_CONTROL_H_

#include "webrtc/base/constructormagic.h"
#include "webrtc/modules/remote_bitrate_estimator/include/bwe_defines.h"

namespace webrtc {

// AimdRateControl - AIMD码率控制器
// 使用加法增加乘法减少策略进行码率控制
class AimdRateControl {
 public:
  AimdRateControl();
  virtual ~AimdRateControl() {}

  // 是否有有效的码率估计
  bool ValidEstimate() const;
  // 设置最小码率
  void SetMinBitrate(int min_bitrate_bps);
  // 获取反馈间隔
  int64_t GetFeedbackInterval() const;

  // 判断是否应该进一步降低码率
  // 条件: 码率超过1个RTT未变化，或进入码率高于当前估计5%以上
  // 用于over-use时决定是否继续降低码率
  bool TimeToReduceFurther(int64_t time_now,
                           uint32_t incoming_bitrate_bps) const;
  // 获取最新码率估计
  uint32_t LatestEstimate() const;
  // 更新带宽估计
  uint32_t UpdateBandwidthEstimate(int64_t now_ms);
  // 设置RTT
  void SetRtt(int64_t rtt);
  // 根据输入更新码率
  void Update(const RateControlInput* input, int64_t now_ms);
  // 设置码率估计
  void SetEstimate(int bitrate_bps, int64_t now_ms);

 private:
  // 根据当前状态和码率调整目标码率
  // - 增加状态: 根据区域选择加法或乘法增长
  // - 减少状态: 设为略低于进入码率
  // - 保持状态: 维持不变，等待队列排空
  uint32_t ChangeBitrate(uint32_t current_bit_rate,
                         uint32_t incoming_bit_rate,
                         int64_t now_ms);
  // 乘法增长
  uint32_t MultiplicativeRateIncrease(int64_t now_ms, int64_t last_ms,
                                      uint32_t current_bitrate_bps) const;
  // 加法增长
  uint32_t AdditiveRateIncrease(int64_t now_ms, int64_t last_ms,
                                int64_t response_time_ms) const;
  // 更新变化周期
  void UpdateChangePeriod(int64_t now_ms);
  // 更新最大码率估计
  void UpdateMaxBitRateEstimate(float incoming_bit_rate_kbps);
  // 改变状态
  void ChangeState(const RateControlInput& input, int64_t now_ms);
  void ChangeState(RateControlState new_state);
  // 改变区域
  void ChangeRegion(RateControlRegion region);

  uint32_t min_configured_bitrate_bps_;      // 配置的最小码率
  uint32_t max_configured_bitrate_bps_;      // 配置的最大码率
  uint32_t current_bitrate_bps_;              // 当前码率
  float avg_max_bitrate_kbps_;               // 最大码率均值
  float var_max_bitrate_kbps_;               // 最大码率方差
  RateControlState rate_control_state_;     // 当前控制状态
  RateControlRegion rate_control_region_;    // 当前控制区域
  int64_t time_last_bitrate_change_;         // 上次码率变化时间
  RateControlInput current_input_;            // 当前输入
  bool updated_;                              // 是否已更新
  int64_t time_first_incoming_estimate_;     // 首次进入估计时间
  bool bitrate_is_initialized_;              // 码率是否已初始化
  float beta_;                               // 减少系数
  int64_t rtt_;                               // 往返时间
  int64_t time_of_last_log_;                 // 上次日志时间
  bool in_experiment_;                        // 是否在实验组
};
}  // namespace webrtc

#endif  // WEBRTC_MODULES_REMOTE_BITRATE_ESTIMATOR_AIMD_RATE_CONTROL_H_
