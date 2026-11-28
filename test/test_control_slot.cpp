/**
 * @file test_control_slot.cpp
 * @brief Verify that the dedicated control slot and stream command region are
 *        isolated in layout, cache lines, sequence counters, and payloads.
 */

#include <array>
#include <cstdint>

#include "page_view.hpp"
#include "shared_page.hpp"

namespace
{
struct ControlFormat
{
  static constexpr size_t PAGE_SIZE = 4096;
  static constexpr uint32_t SLOT_COUNT = 57;
  static constexpr uint32_t COMMAND_MAGIC = 0x31444D47U;
  static constexpr bool CONTROL_SLOT = true;
};

struct Sample
{
  uint32_t words[16];
};

struct CommandPayload
{
  uint32_t magic;
  uint16_t type;
  uint16_t seq;
  uint8_t bytes[16];
};

constexpr uint32_t TAG = 7u;
constexpr auto LAYOUT =
    LibXR::make_page_layout<ControlFormat, Sample, CommandPayload, TAG>();

static_assert(LAYOUT.control_offset == 4000u);
static_assert(LAYOUT.region_offset == 4064u);
static_assert(LibXR::channel_table_fits<4>(LAYOUT));
}  // namespace

#define REQUIRE_TRUE(cond) \
  do                       \
  {                        \
    if (!(cond))           \
    {                      \
      return 1;            \
    }                      \
  } while (0)

int main()
{
  std::array<uint8_t, ControlFormat::PAGE_SIZE> storage{};
  LibXR::PageCore<LibXR::NoCoherence> core(storage.data(), LAYOUT,
                                           LibXR::NoCoherence{});
  REQUIRE_TRUE(core.Initialize() == LibXR::PageMagicStatus::FORMATTED);

  LibXR::PageView<LibXR::NoCoherence> view(storage.data(), storage.size(),
                                           LibXR::NoCoherence{});
  REQUIRE_TRUE(view.Valid());
  REQUIRE_TRUE(view.HasControlSlot());
  REQUIRE_TRUE(view.Layout().control_offset == 4000u);
  REQUIRE_TRUE(view.Layout().region_offset == 4064u);

  uint32_t ctrl_seq = 0;
  REQUIRE_TRUE(view.WriteControl(5u, nullptr, 0u, &ctrl_seq) == LibXR::ErrorCode::OK);
  REQUIRE_TRUE(ctrl_seq == 1u);

  // Overwrite the vision stream slot multiple times; the control slot must stay intact.
  const std::array<uint8_t, 16> vision_bytes{0x11, 0x22, 0x33, 0x44};
  for (uint32_t i = 1; i <= 5; ++i)
  {
    uint32_t vis_seq = 0;
    REQUIRE_TRUE(view.WriteCommand(4u, vision_bytes.data(), vision_bytes.size(),
                                   &vis_seq) == LibXR::ErrorCode::OK);
    REQUIRE_TRUE(vis_seq == i);
  }

  LibXR::PageLayout ctrl_layout = LAYOUT;
  ctrl_layout.region_offset = LAYOUT.control_offset;
  LibXR::ReferenceCore<LibXR::NoCoherence> ctrl_ref(storage.data(), ctrl_layout,
                                                    LibXR::NoCoherence{});
  CommandPayload ctrl_read{};
  uint32_t observed_ctrl_seq = 0;
  REQUIRE_TRUE(ctrl_ref.Read(&ctrl_read, &observed_ctrl_seq, 4u) == LibXR::ErrorCode::OK);
  REQUIRE_TRUE(observed_ctrl_seq == 1u);
  REQUIRE_TRUE(ctrl_read.magic == ControlFormat::COMMAND_MAGIC);
  REQUIRE_TRUE(ctrl_read.type == 5u);
  REQUIRE_TRUE(ctrl_read.seq == 1u);

  LibXR::ReferenceCore<LibXR::NoCoherence> vis_ref(storage.data(), LAYOUT,
                                                   LibXR::NoCoherence{});
  CommandPayload vis_read{};
  uint32_t observed_vis_seq = 0;
  REQUIRE_TRUE(vis_ref.Read(&vis_read, &observed_vis_seq, 4u) == LibXR::ErrorCode::OK);
  REQUIRE_TRUE(observed_vis_seq == 5u);
  REQUIRE_TRUE(vis_read.magic == ControlFormat::COMMAND_MAGIC);
  REQUIRE_TRUE(vis_read.type == 4u);
  REQUIRE_TRUE(vis_read.seq == 5u);
  REQUIRE_TRUE(vis_read.bytes[0] == 0x11u);

  REQUIRE_TRUE(view.ControlSeq() == 1u);
  REQUIRE_TRUE(view.Seq() == 5u);
  return 0;
}
