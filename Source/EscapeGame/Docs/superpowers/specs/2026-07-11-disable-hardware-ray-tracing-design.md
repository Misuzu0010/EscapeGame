# Disable Hardware Ray Tracing for GPU Crash Isolation

## Goal

Test whether the repeated NVIDIA `Error_DMA_PageFault` / `DXGI_ERROR_DEVICE_HUNG`
crashes are caused by EscapeGame's hardware ray tracing path. The project will
retain Lumen global illumination through software mesh-distance-field tracing.

## Scope

Only `Config/DefaultEngine.ini` will change:

- Set `r.RayTracing=False`.
- Set `r.RayTracing.RayTracingProxies.ProjectEnabled=False`.
- Set `r.RayTracing.Shadows=False`.
- Set `r.Lumen.TraceMeshSDFs=1`.

DX12, SM6, virtual shadow maps, the startup map, project content, and source
code are out of scope.

## Validation

1. Start the editor with the default `Demonstration` map after the config edit.
2. Inspect the fresh editor log to confirm the four effective CVars above.
3. Treat a successful load without a GPU crash as evidence that the hardware
   ray tracing path is involved, not as proof of a particular engine or driver
   bug.
4. If the editor still crashes, preserve the new GPU dump and compare its active
   shader type and breadcrumb path with the previous ray tracing crashes.

## Rollback

Restore the prior values: `r.RayTracing=True`,
`r.RayTracing.RayTracingProxies.ProjectEnabled=True`,
`r.RayTracing.Shadows=True`, and `r.Lumen.TraceMeshSDFs=0`.
