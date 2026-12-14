void sceMpegQueryStreamSize(Implementation& implementation, psprecomp::State& state) {
#if !defined(__PSP__)
  (void)implementation;
  const auto* header = psprecomp::mapped_address(state, state.gpr[4], 144U);
  auto* output = mpeg_state::guest_pointer<std::uint32_t>(state, state.gpr[5]);
  if (header == nullptr || output == nullptr) {
    state.gpr[2] = mpeg_state::invalid_address;
    return;
  }
  const auto parsed = mpeg_state::parse_psmf_header(
      std::span<const std::uint8_t>(header, 144U));
  if (!parsed) {
    *output = 0U;
    state.gpr[2] = mpeg_state::invalid_value;
    return;
  }
  if (std::getenv("RGL_TRACE_PSMF") != nullptr) {
    static std::uint32_t query_index = 0;
    std::fprintf(stderr, "[psmf] size-query=%u size=%u first=%lld last=%lld ra=%08x pc=%08x\n",
                 ++query_index, parsed->stream_size,
                 static_cast<long long>(parsed->first_timestamp),
                 static_cast<long long>(parsed->last_timestamp), state.gpr[31], state.pc);
  }
  if (std::getenv("RGL_SKIP_TUTORIAL_FMV") != nullptr &&
      parsed->stream_size == 15599616U) {
    mpeg_state::skip_tutorial_movie_pending = true;
    std::fprintf(stderr, "[psmf] tutorial controller exit armed\n");
  }
  *output = parsed->stream_size;
  state.gpr[2] = 0U;
#else
  (void)implementation;
  state.gpr[2] = unimplemented;
#endif
}
