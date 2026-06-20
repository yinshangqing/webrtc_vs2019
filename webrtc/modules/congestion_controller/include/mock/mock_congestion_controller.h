/*
 *  Copyright (c) 2015 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 *
 *  拥塞控制器Mock类 - 用于单元测试
 *
 *  提供CongestionController的模拟实现，方便在测试中：
 *  - 模拟网络状态变化
 *  - 模拟带宽估计更新
 *  - 验证回调是否被正确调用
 *
 *  使用Google Mock框架实现
 */

#ifndef WEBRTC_MODULES_CONGESTION_CONTROLLER_INCLUDE_MOCK_MOCK_CONGESTION_CONTROLLER_H_
#define WEBRTC_MODULES_CONGESTION_CONTROLLER_INCLUDE_MOCK_MOCK_CONGESTION_CONTROLLER_H_

#include "testing/gmock/include/gmock/gmock.h"
#include "webrtc/base/constructormagic.h"
#include "webrtc/base/socket.h"
#include "webrtc/modules/congestion_controller/include/congestion_controller.h"

namespace webrtc {
namespace test {

// Mock观察者 - 模拟CongestionController::Observer
class MockCongestionObserver : public CongestionController::Observer {
 public:
  // Mock网络变化回调
  MOCK_METHOD3(OnNetworkChanged,
               void(uint32_t bitrate_bps,
                    uint8_t fraction_loss,
                    int64_t rtt_ms));
};

// Mock拥塞控制器 - 继承自CongestionController但使用Mock
// 允许测试中覆盖特定方法的行为
class MockCongestionController : public CongestionController {
 public:
  MockCongestionController(Clock* clock,
                           Observer* observer,
                           RemoteBitrateObserver* remote_bitrate_observer)
      : CongestionController(clock, observer, remote_bitrate_observer) {}

  // Mock带宽设置方法
  MOCK_METHOD3(SetBweBitrates,
               void(int min_bitrate_bps,
                    int start_bitrate_bps,
                    int max_bitrate_bps));
  // Mock网络状态信号
  MOCK_METHOD1(SignalNetworkState, void(NetworkState state));
  // Mock获取码率控制器
  MOCK_CONST_METHOD0(GetBitrateController, BitrateController*());
  // Mock获取远程带宽估计器
  MOCK_METHOD1(GetRemoteBitrateEstimator,
                     RemoteBitrateEstimator*(bool send_side_bwe));
  // Mock获取队列延迟
  MOCK_CONST_METHOD0(GetPacerQueuingDelayMs, int64_t());
  // Mock获取PacedSender
  MOCK_METHOD0(pacer, PacedSender*());
  // Mock获取PacketRouter
  MOCK_METHOD0(packet_router, PacketRouter*());
  // Mock获取传输反馈观察者
  MOCK_METHOD0(GetTransportFeedbackObserver, TransportFeedbackObserver*());
  // Mock更新PacedSender码率
  MOCK_METHOD3(UpdatePacerBitrate,
               void(int bitrate_kbps,
                    int max_bitrate_kbps,
                    int min_bitrate_kbps));
  // Mock发送包回调
  MOCK_METHOD1(OnSentPacket, void(const rtc::SentPacket& sent_packet));

  RTC_DISALLOW_IMPLICIT_CONSTRUCTORS(MockCongestionController);
};
}  // namespace test
}  // namespace webrtc
#endif  // WEBRTC_MODULES_CONGESTION_CONTROLLER_INCLUDE_MOCK_MOCK_CONGESTION_CONTROLLER_H_
