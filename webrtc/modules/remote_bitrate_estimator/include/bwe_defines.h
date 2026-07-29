/*
 *  Copyright (c) 2012 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

/*
 *  BWE定义文件 - 带宽估计相关的枚举和数据结构
 *
 *  核心定义:
 *  - BandwidthUsage: 带宽使用状态的枚举
 *    kBwNormal - 正常使用(当前码率合适)
 *    kBwUnderusing - 未充分利用(可以提高码率)
 *    kBwOverusing - 过度使用(需要降低码率)
 *
 *  - RateControlState: 速率控制状态
 *    kRcHold - 保持状态(维持当前码率,等待队列排空)
 *    kRcIncrease - 增加状态(稳步提高码率)
 *    kRcDecrease - 减少状态(检测到拥塞,快速降低码率)
 *
 *  - RateControlRegion: 速率控制区域
 *    kRcNearMax - 接近最大估计值
 *    kRcAboveMax - 超过最大估计值
 *    kRcMaxUnknown - 最大估计值未知
 *
 *  - RateControlInput: 速率控制的输入数据
 *    包含当前带宽使用状态、可选的进入码率、以及噪声方差
 *
 *  用途:
 *  - OveruseDetector使用BandwidthUsage报告拥塞检测结果
 *  - AimdRateControl根据RateControlState调整目标码率
 *  - RemoteBitrateEstimator汇总上述状态并输出最终估计
 */

#ifndef WEBRTC_MODULES_REMOTE_BITRATE_ESTIMATOR_INCLUDE_BWE_DEFINES_H_
#define WEBRTC_MODULES_REMOTE_BITRATE_ESTIMATOR_INCLUDE_BWE_DEFINES_H_

#include "webrtc/base/optional.h"
#include "webrtc/typedefs.h"

#define BWE_MAX(a, b) ((a) > (b) ? (a) : (b))
#define BWE_MIN(a, b) ((a) < (b) ? (a) : (b))

namespace webrtc {

static const int64_t kBitrateWindowMs = 1000;

// 带宽使用状态枚举 - 用于描述网络当前的拥塞状态
enum BandwidthUsage {
  kBwNormal = 0,     // 正常使用(当前码率合适,网络稳定)
  kBwUnderusing = 1, // 未充分利用(带宽有剩余,可以提高码率)
  kBwOverusing = 2,  // 过度使用(检测到拥塞,需要降低码率)
};

// 速率控制状态枚举 - AIMD速率控制器的内部状态机
enum RateControlState {
  kRcHold,     // 保持状态(维持当前码率,等待队列排空)
  kRcIncrease, // 增加状态(稳步提高码率)
  kRcDecrease  // 减少状态(检测到拥塞,快速降低码率)
};

// 速率控制区域枚举 - 描述当前估计值相对于历史最大值的位置
enum RateControlRegion {
  kRcNearMax,    // 接近最大估计值(需谨慎提升)
  kRcAboveMax,   // 超过最大估计值(快速增长阶段)
  kRcMaxUnknown  // 最大估计值未知(初始或历史数据不足)
};

// 速率控制输入 - 传递给AimdRateControl以进行码率调整
struct RateControlInput {
  RateControlInput(BandwidthUsage bw_state,
                   const rtc::Optional<uint32_t>& incoming_bitrate,
                   double noise_var)
      : bw_state(bw_state),
        incoming_bitrate(incoming_bitrate),
        noise_var(noise_var) {}

  BandwidthUsage bw_state;              // 带宽使用状态(OveruseDetector的判断结果)
  rtc::Optional<uint32_t> incoming_bitrate; // 进入码率(可选,用于快速响应)
  double noise_var;                     // 噪声方差(用于判断拥塞检测的可靠性)
};
}  // namespace webrtc

#endif  // WEBRTC_MODULES_REMOTE_BITRATE_ESTIMATOR_INCLUDE_BWE_DEFINES_H_
