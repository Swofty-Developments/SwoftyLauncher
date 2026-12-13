#pragma once

#include <windows.h>
#include <d3d12.h>

namespace render::d3d12 {

// Test-only observer. It reports what was bound on an actual submitted draw.
// It does not publish projection data to shaders.
using DepthResourceFilter = bool (*)(ID3D12Resource *);
bool arm_depth_writer_probe(DepthResourceFilter filter);
void depth_writer_target(ID3D12GraphicsCommandList *list, const D3D12_CPU_DESCRIPTOR_HANDLE *dsv);
void depth_writer_copy(ID3D12GraphicsCommandList *list, ID3D12Resource *source, ID3D12Resource *copy);
void depth_writer_texture_write(ID3D12GraphicsCommandList *list, ID3D12Resource *target);
void depth_writer_submit(ID3D12CommandQueue *queue, UINT count, ID3D12CommandList *const *lists);
void depth_writer_trace_next(unsigned limit);
void depth_writer_reset(ID3D12GraphicsCommandList *list);

}
