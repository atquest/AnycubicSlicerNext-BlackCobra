#pragma once

namespace Slic3r {

// Hands memory that was freed back to the system. The allocators keep it for reuse, which after a slice is
// often several hundred MB. Takes up to a few tenths of a second, so call it only after a large job.
void release_freed_memory();

} // namespace Slic3r
