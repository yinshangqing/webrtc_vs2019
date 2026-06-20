/*
 *  Copyright (c) 2012 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 *
 *  过度使用检测器 (Overuse Detector)
 *
 *  功能:
 *  - 基于包间延迟变化检测网络拥塞
 *  - 维护一个自适应阈值来判断延迟是否异常
 *
 *  检测状态 (BandwidthUsage):
 *  - kBwNormal: 带宽使用正常
 *  - kBwUnderusing: 带宽利用不足
 *  - kBwOverusing: 带宽过度使用(拥塞)
 *
 *  工作原理:
 *  1. 接收来自InterArrival的延迟估计
 *  2. 将当前延迟偏移与自适应阈值比较
 *  3. 如果延迟持续超过阈值，状态变为kBwOverusing
 *  4. 如果延迟低于阈值，状态变为kBwUnderusing
 *
 *  自适应阈值:
 *  - 阈值会根据网络状况动态调整
 *  - k_up_和k_down_控制阈值的增减速度
 *  - 阈值不能小于一个最小值(OverUseDetectorOptions)
 *
 *  使用场景:
 *  - 与OveruseEstimator配合使用
 *  - AimdRateControl根据检测结果调整码率
 */
#ifndef WEBRTC_MODULES_REMOTE_BITRATE_ESTIMATOR_OVERUSE_DETECTOR_H_
#define WEBRTC_MODULES_REMOTE_BITRATE_ESTIMATOR_OVERUSE_DETECTOR_H_

#include <list>

#include "webrtc/base/constructormagic.h"
#include "webrtc/modules/include/module_common_types.h"
#include "webrtc/modules/remote_bitrate_estimator/include/bwe_defines.h"
#include "webrtc/typedefs.h"

namespace webrtc {

enum RateControlRegion;

// 检查自适应阈值实验是否被禁用
bool AdaptiveThresholdExperimentIsDisabled();

// OveruseDetector - 带宽过度使用检测器
// 基于包间延迟偏移检测网络拥塞
class OveruseDetector {
 public:
  explicit OveruseDetector(const OverUseDetectorOptions& options);
  virtual ~OveruseDetector();

  // 根据估计的到达时间间隔偏移更新检测状态
  // 参数:
  // - offset: 估计的延迟偏移
  // - timestamp_delta: 时间戳增量，表示检测更新之间的时间
  // - num_of_deltas: 偏移估计所基于的增量数量
  // - now_ms: 当前时间
  // 返回: 更新后的检测状态
  BandwidthUsage Detect(double offset,
                        double timestamp_delta,
                        int num_of_deltas,
                        int64_t now_ms);

  // 获取当前检测状态
  BandwidthUsage State() const;

 private:
  // 更新自适应阈值
  void UpdateThreshold(double modified_offset, int64_t now_ms);
  // 初始化实验
  void InitializeExperiment();

  bool in_experiment_;                    // 是否在实验组
  double k_up_;                           // 阈值上升系数
  double k_down_;                         // 阈值下降系数
  double overusing_time_threshold_;       // 过度使用时间阈值
  // 第一个成员变量，必须可复制
  webrtc::OverUseDetectorOptions options_;
  double threshold_;                       // 当前阈值
  int64_t last_update_ms_;                // 上次更新时间
  double prev_offset_;                    // 上次偏移值
  double time_over_using_;                // 过度使用持续时间
  int overuse_counter_;                   // 过度使用计数器
  BandwidthUsage hypothesis_;             // 当前假设状态

  RTC_DISALLOW_COPY_AND_ASSIGN(OveruseDetector);
};
}  // namespace webrtc

#endif  // WEBRTC_MODULES_REMOTE_BITRATE_ESTIMATOR_OVERUSE_DETECTOR_H_
