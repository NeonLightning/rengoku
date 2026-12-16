// Included after HLE definitions so all guest-visible state is available.
} // namespace refract
namespace checkpoint {
using I = refract::Implementation;
inline void fields(Archive& a, psprecomp::State& s) {
  a(s.gpr,s.hi,s.lo,s.fpr,s.fcr31,s.vfpu,s.vfpu_ctrl,s.pc,
    s.branch_pending,s.branch_target,s.stop_reason,s.fault_address,
    s.fault_instruction,s.fault_pc);
}
inline void fields(Archive& a,I::GuestThread& s) {
  a(s.uid,s.name,s.entry,s.priority,s.stack_address,s.stack_size,s.tls_address,
    s.state,s.wakeup_count,s.checkpoint_interrupts,s.finished,s.result);
}
inline void fields(Archive& a,I::Semaphore& s) { a(s.name,s.count,s.maximum,s.next_wait_ticket,s.waiting_tickets); }
inline void fields(Archive& a,I::Mutex& s) { a(s.name,s.lock_count,s.owner_thread_id); }
inline void fields(Archive& a,I::EventFlag& s) { a(s.name,s.attributes,s.initial_bits,s.bits,s.waiting_threads); }
inline void fields(Archive& a,I::Mailbox& s) { a(s.name,s.attributes,s.messages,s.deleted); }
inline void fields(Archive& a,mailbox_state::Message& s) { a(s.address,s.priority); }
inline void fields(Archive& a,I::MemoryBlock& s) { a(s.address,s.size); }
inline void fields(Archive& a,I::FixedPool& s) { a(s.backing,s.available); }
inline void fields(Archive& a,I::VariablePool& s) { a(s.backing,s.available,s.allocated); }
inline void fields(Archive& a,I::Callback& s) { a(s.entry,s.common_argument); }
inline void fields(Archive& a,I::GeCallback& s) { a(s.signal_entry,s.signal_argument,s.finish_entry,s.finish_argument); }
inline void fields(Archive& a,I::SubInterrupt& s) {
 a(s.checkpoint_callback_state,s.interrupt_number,s.sub_interrupt_number,s.handler,s.argument,s.firings,s.enabled,s.cancelled);
}
inline void fields(Archive& a,I::Module& s) { a(s.path,s.started); }
inline void fields(Archive& a,I::Directory& s) {
  auto n=a.count(s.entries.size());
  if(a.reading)s.entries.resize(n);
  for(auto& e:s.entries){auto p=e.path();a(p);if(a.reading)e=std::filesystem::directory_entry(p);}
  a(s.next);
}
inline void fields(Archive& a,io_state::FileView& s) { a(s.base,s.size); }
inline void fields(Archive& a,refract::ge::CallFrame& s) { a(s.return_address,s.offset_address); }
inline void fields(Archive& a,refract::ge::DisplayList& s) { a(s.id,s.start_address,s.program_counter,s.stall_address,s.callback_id,s.call_stack,s.state,s.bounding_box_visible); }
inline void fields(Archive& a,refract::ge::Scheduler& s) { s.checkpoint_fields(a); }
inline void fields(Archive& a,refract::ge::State& s) {
  a(s.commands,s.vertex_address,s.index_address,s.offset_address,s.world_matrix,
    s.view_matrix,s.projection_matrix,s.texture_matrix,s.bone_matrices,s.clut,
    s.world_matrix_index,s.view_matrix_index,s.projection_matrix_index,
    s.texture_matrix_index,s.bone_matrix_index,s.address_translation_width,s.texture_generation);
  if(a.reading){s.texture_cache.clear();s.trace.clear();}
}
inline void fields(Archive& a,refract::audio_state::Channel& s) { a(s.reserved,s.sample_count,s.format,s.left_volume,s.right_volume); }
inline void fields(Archive& a,refract::ctrl_state::Settings& s) { a(s.sampling_cycle,s.sampling_mode,s.idle_reset,s.idle_back); }
inline void fields(Archive& a,refract::sas_state::Voice& s) {
  a(s.configured,s.playing,s.on,s.paused,s.loop,s.requested_loop,s.indefinite,
    s.type,s.source_address,s.source_size,s.remaining_samples,s.pitch,s.envelope_height,
    s.left_volume,s.right_volume,s.effect_left_volume,s.effect_right_volume,s.position,
    s.loop_start,s.envelope_configured,s.envelope_phase,s.attack_rate,s.decay_rate,
    s.sustain_rate,s.release_rate,s.sustain_level,s.attack_curve,s.decay_curve,
    s.sustain_curve,s.release_curve,s.samples);
}
inline void fields(Archive& a,refract::sas_state::Core& s) { a(s.grain,s.output_mode,s.voices,s.mix_buffer); }
inline void fields(Archive& a,refract::atrac_state::Track& s) {
 a(s.codec_type,s.channels,s.sample_rate,s.bitrate,s.block_align,s.file_size,
   s.data_offset,s.data_size,s.end_sample,s.first_sample_offset,s.loop_start,
   s.loop_end,s.loop_play_count,s.joint_stereo);
}
inline void fields(Archive& a,refract::atrac_state::Decoder& s) {
 bool initialized=s.atrac3plus||s.atrac3;
 a(initialized,s.requested_codec_type,s.track,s.guest_buffer,s.guest_buffer_size,
   s.encoded,s.data_cursor,s.pending_write_pointer,s.pending_writable_bytes,
   s.pending_read_offset,s.decoded_samples,s.decoded_frames,s.skip_samples,
   s.loop_count,s.finished,s.loop_pending,s.audible_reported,s.last_peak,s.internal_error);
 if(a.reading && initialized) {
   refract::atrac_state::Decoder rebuilt(s.requested_codec_type);
   if(!rebuilt.set_data(s.encoded.data(),s.encoded.size(),s.guest_buffer))
     throw std::runtime_error("cannot reconstruct ATRAC decoder");
   if(!s.track.block_align || s.data_cursor<s.track.data_offset ||
      s.data_cursor>s.encoded.size())
     throw std::runtime_error("invalid ATRAC playback position");
   // Rebuild overlap history with the same preroll used by the runtime seek API.
   auto frame=(s.data_cursor-s.track.data_offset)/s.track.block_align;
   for(auto n=frame>2?frame-2:0;n<frame;++n)
     if(!rebuilt.decode_preroll_packet(s.track.data_offset+n*s.track.block_align))
       throw std::runtime_error("cannot restore ATRAC overlap history");
   std::swap(s.atrac3plus,rebuilt.atrac3plus);
   std::swap(s.atrac3,rebuilt.atrac3);
 }
}
struct OpenFile {
  std::filesystem::path path;
  int flags{};
  std::int64_t offset{};
  std::uint64_t size{};
};
inline void fields(Archive& a,OpenFile& f) { a(f.path,f.flags,f.offset,f.size); }
struct Image {
  std::unique_ptr<I> runtime=std::make_unique<I>();
  std::vector<std::uint8_t> ram;
  std::unordered_set<int> live;
  std::unordered_map<int,OpenFile> files;
  std::array<refract::audio_state::Channel,8> channels;
  refract::audio_state::Channel output2;
  refract::ctrl_state::Settings controls;
  std::unordered_map<std::uint32_t,refract::sas_state::Core> sas;
  std::unordered_map<int,std::shared_ptr<refract::atrac_state::Decoder>> atrac;
  std::uint64_t elapsed{};
  std::uint64_t image_hash{};
};
inline void fields(Archive& a,Image& s) {
  auto& i=*s.runtime;
  a(s.image_hash,i.memory_base,i.memory_size,s.ram,i.scratchpad,i.video_memory,
    i.volatile_memory,s.live,i.threads,i.semaphores,i.mutexes,i.event_flags,
    i.mailboxes,i.memory_blocks,i.fixed_pools,i.variable_pools,i.callbacks,
    i.ge_callbacks,i.sub_interrupts,i.modules,i.next_file,i.next_uid,i.heap_cursor,i.free_heap_blocks,
    i.stack_cursor,i.graphics,i.ge_scheduler,s.files,i.file_views,i.sector_files,
    i.async_results,i.directories,i.current_directory,i.displayed_frames,
    i.submitted_ge_lists,s.elapsed,i.start_unix_seconds,s.channels,s.output2,
    s.controls,s.sas,s.atrac);
}
inline std::uint64_t checksum(const std::vector<std::uint8_t>& bytes) {
  std::uint64_t h=0xcbf29ce484222325ULL;
  for(auto b:bytes){h^=b;h*=0x100000001b3ULL;}return h;
}
inline std::uint64_t guest_image_hash{};
} // namespace checkpoint
namespace refract {

static void checkpoint_notify(Implementation& i) {
  i.exit_changed.notify_all();
  i.guest_execution_changed.notify_all();
  std::lock_guard lock(i.objects_mutex);
  for(auto& [id,o]:i.semaphores)o->changed.notify_all();
  for(auto& [id,o]:i.mutexes)o->changed.notify_all();
  for(auto& [id,o]:i.event_flags)o->changed.notify_all();
  for(auto& [id,o]:i.mailboxes)o->changed.notify_all();
  for(auto& [id,o]:i.fixed_pools)o->changed.notify_all();
  for(auto& [id,o]:i.variable_pools)o->changed.notify_all();
  for(auto& [id,o]:i.threads)o->sleep_changed.notify_all();
}
struct CheckpointBarrier {
  Implementation& i;
  std::unique_ptr<GuestExecutionLock> execution;
  explicit CheckpointBarrier(Implementation& impl):i(impl) {
    checkpoint::requested.store(true,std::memory_order_release);
    checkpoint_notify(i);
    std::unique_lock lock(checkpoint::mutex);
    if(!checkpoint::changed.wait_for(lock,std::chrono::seconds(3),[]{
        return checkpoint::parked.size()==checkpoint::active.size();})) {
      checkpoint::resume();
      throw std::runtime_error("threads did not reach a checkpoint boundary");
    }
    lock.unlock();
    execution=std::make_unique<GuestExecutionLock>(i);
  }
  ~CheckpointBarrier(){execution.reset();checkpoint::resume();}
};
// The frontend owns this barrier on its event thread. Save/load from the
// terminal must reuse it so the guest stays parked until the menu closes.
static thread_local std::unique_ptr<CheckpointBarrier> terminal_pause;
static thread_local std::uint64_t frozen_elapsed;

bool pause_for_terminal(bool pause) {
  if (pause == bool(terminal_pause)) return true;
  auto& impl = Runtime::instance().implementation();
  if (pause) {
    try {
      terminal_pause = std::make_unique<CheckpointBarrier>(impl);
      frozen_elapsed = impl.elapsed_microseconds();
    } catch (const std::exception& e) {
      host::checkpoint_notification(std::string("Cannot pause: ") + e.what());
      return false;
    }
  } else {
    impl.start_monotonic_microseconds = host::monotonic_microseconds() - frozen_elapsed;
    terminal_pause.reset();
  }
  return true;
}

static void checkpoint_supported(Implementation& i) {
  if(mpeg_state::has_media_engines())throw std::runtime_error("wait until movie playback has finished before saving/loading");
  if(i.active_utility || i.savedata_status || i.osk_status || i.message_dialog_status)
    throw std::runtime_error("close system dialogs before saving/loading");
  for(auto& [id,a]:i.alarms)if(!a->cancelled)throw std::runtime_error("active alarms are not checkpointable yet");


  if(checkpoint::active.contains(1))throw std::runtime_error("wait until game startup finishes before saving");
}
static std::unique_ptr<checkpoint::Image> capture_checkpoint(Implementation& i) {
  checkpoint_supported(i);
  auto image=std::make_unique<checkpoint::Image>();
  auto& s=*image; auto& d=*s.runtime;
  s.image_hash=checkpoint::guest_image_hash;
  s.ram.assign(i.memory,i.memory+i.memory_size);
  d.memory_base=i.memory_base;d.memory_size=i.memory_size;
  d.scratchpad=i.scratchpad;d.video_memory=i.video_memory;d.volatile_memory=i.volatile_memory;
  // Snapshot the serializable kernel fields through the same schema as load.
  checkpoint::Archive a;
  a(i.threads,i.semaphores,i.mutexes,i.event_flags,i.mailboxes,i.memory_blocks,
    i.fixed_pools,i.variable_pools,i.callbacks,i.ge_callbacks,i.sub_interrupts,i.modules,
    i.next_file,i.next_uid,i.heap_cursor,i.free_heap_blocks,i.stack_cursor,
    i.graphics,i.ge_scheduler,i.file_views,i.sector_files,i.async_results,
    i.directories,i.current_directory,i.displayed_frames,i.submitted_ge_lists,i.start_unix_seconds);
  a.reading=true;
  a(d.threads,d.semaphores,d.mutexes,d.event_flags,d.mailboxes,d.memory_blocks,
    d.fixed_pools,d.variable_pools,d.callbacks,d.ge_callbacks,d.sub_interrupts,d.modules,
    d.next_file,d.next_uid,d.heap_cursor,d.free_heap_blocks,d.stack_cursor,
    d.graphics,d.ge_scheduler,d.file_views,d.sector_files,d.async_results,
    d.directories,d.current_directory,d.displayed_frames,d.submitted_ge_lists,d.start_unix_seconds);
  for(auto& [id,state]:checkpoint::active){s.live.insert(id);if(!d.threads.contains(id))throw std::runtime_error("unregistered guest thread");}
  checkpoint::Archive audio;
  audio(atrac_state::decoders());audio.reading=true;audio(s.atrac);
  s.elapsed=terminal_pause ? frozen_elapsed : i.elapsed_microseconds();
  s.channels=audio_state::channels();s.output2=audio_state::output2();s.controls=ctrl_state::settings();s.sas=sas_state::cores();
  for(auto& [id,fd]:i.files) {
    checkpoint::OpenFile f;
    const auto info=i.open_file_info.find(id);
    if(info==i.open_file_info.end() ||
       (info->second.flags & (O_WRONLY | O_RDWR)) != 0)
      throw std::runtime_error("close writable guest files before saving");
    f.flags=O_RDONLY;
    f.path=std::filesystem::absolute(info->second.path);
    f.offset=host_file::seek(fd,0,SEEK_CUR);
    f.size=std::filesystem::file_size(f.path);
    if(f.offset<0)throw std::runtime_error("unseekable guest file");
    s.files.emplace(id,std::move(f));
  }
  return image;
}
static void write_checkpoint(const std::filesystem::path& path,checkpoint::Image& s) {
  checkpoint::Archive a;a(s);
  const std::uint64_t magic=0x315453474e4552ULL,version=3,size=a.bytes.size(),hash=checkpoint::checksum(a.bytes);
  if(!path.parent_path().empty())std::filesystem::create_directories(path.parent_path());
  auto temporary=path;temporary+=".tmp";
  std::ofstream f(temporary,std::ios::binary|std::ios::trunc);
  f.write(reinterpret_cast<const char*>(&magic),8);f.write(reinterpret_cast<const char*>(&version),8);
  f.write(reinterpret_cast<const char*>(&size),8);f.write(reinterpret_cast<const char*>(&hash),8);
  f.write(reinterpret_cast<const char*>(a.bytes.data()),a.bytes.size());f.flush();
  if(!f)throw std::runtime_error("checkpoint write failed");f.close();
  std::filesystem::rename(temporary,path);
}
static std::unique_ptr<checkpoint::Image> read_checkpoint(const std::filesystem::path& path,Implementation& i) {
  std::ifstream f(path,std::ios::binary);std::uint64_t magic{},version{},size{},hash{};
  f.read(reinterpret_cast<char*>(&magic),8);f.read(reinterpret_cast<char*>(&version),8);
  f.read(reinterpret_cast<char*>(&size),8);f.read(reinterpret_cast<char*>(&hash),8);
  if(!f||magic!=0x315453474e4552ULL||version!=3||size>256U*1024U*1024U)throw std::runtime_error("invalid checkpoint header");
  checkpoint::Archive a;a.reading=true;a.bytes.resize(size);
  f.read(reinterpret_cast<char*>(a.bytes.data()),size);
  if(!f||f.peek()!=std::char_traits<char>::eof()||checkpoint::checksum(a.bytes)!=hash)throw std::runtime_error("corrupt checkpoint");
  auto s=std::make_unique<checkpoint::Image>();a(*s);
  if(a.cursor!=size||s->image_hash!=checkpoint::guest_image_hash||s->runtime->memory_base!=i.memory_base||s->runtime->memory_size!=i.memory_size||s->ram.size()!=i.memory_size)
    throw std::runtime_error("checkpoint does not match this game image");
  for(auto id:s->live)if(!s->runtime->threads.contains(id)||!s->runtime->threads.at(id)->state)throw std::runtime_error("missing saved thread");
  if(s->runtime->scratchpad.size()!=i.scratchpad.size()||s->runtime->video_memory.size()!=i.video_memory.size()||s->runtime->volatile_memory.size()!=i.volatile_memory.size())throw std::runtime_error("invalid memory region size");
  return s;
}
// Version 3 checkpoints store absolute host paths. Rebase recognizable
// disc and memory stick paths onto the current workspace when restoring.
static std::filesystem::path checkpoint_path(
    const Implementation& i, const std::filesystem::path& saved) {
  if (saved.empty()) return saved;
  auto portable = saved;
#ifndef _WIN32
  // Windows drive paths may contain backslashes, which are ordinary
  // filename characters on POSIX.
  auto text = saved.string();
  if (text.size() > 2 && text[1] == ':' && text[2] == '\\') {
    std::replace(text.begin(), text.end(), '\\', '/');
    portable = text;
  }
#endif
  if (portable == i.disc_image ||
      (portable.filename() == "disc.iso" &&
       portable.parent_path().filename() == "original"))
    return i.disc_image;
  for (auto it=portable.begin(); it!=portable.end(); ++it) {
    if (*it!="disc" && *it!="ms0") continue;
    auto path = *it=="disc" ? i.configuration.disc_root
                           : i.configuration.writable_root;
    for (auto suffix=std::next(it); suffix!=portable.end(); ++suffix) {
      if (*suffix==".." || suffix->has_root_path())
        throw std::runtime_error("invalid path in checkpoint");
      path /= *suffix;
    }
    return path;
  }
  return saved;
}

static void apply_checkpoint(Implementation& i,checkpoint::Image& s,bool startup) {
  auto& d=*s.runtime;
  if(!startup) {
    std::unordered_set<int> live;
    for(auto& [id,state]:checkpoint::active)live.insert(id);
    if(live!=s.live)throw std::runtime_error("live thread set changed; load this state at startup");
  }
  if(!startup) {
    if(i.sub_interrupts.size()!=d.sub_interrupts.size())throw std::runtime_error("interrupt set changed; load at startup");
    for(auto& [id,saved]:d.sub_interrupts) {
      if(!i.sub_interrupts.contains(id) || i.sub_interrupts.at(id)->cancelled!=saved->cancelled)
        throw std::runtime_error("interrupt set changed; load at startup");
    }
  }
  // Open and validate every external resource before touching the live state.
  std::unordered_map<int,int> opened;
  std::unordered_map<int,Implementation::OpenFileInfo> opened_info;
  d.current_directory=checkpoint_path(i,d.current_directory);
  for (auto& [id,module]:d.modules)
    module.path=checkpoint_path(i,module.path);
  for (auto& [id,directory]:d.directories)
    for (auto& entry:directory.entries)
      entry=std::filesystem::directory_entry(checkpoint_path(i,entry.path()));
  try {
    for(auto& [id,f]:s.files) {
      const auto path=(d.file_views.contains(id)||d.sector_files.contains(id))
          ? i.disc_image : checkpoint_path(i,f.path);
      if(std::filesystem::file_size(path)!=f.size)throw std::runtime_error("saved guest file changed");
      int fd=host_file::open(path,O_RDONLY,0);
      if(fd<0)throw std::runtime_error("cannot reopen guest file");
      opened.emplace(id,fd);
      opened_info.emplace(id,Implementation::OpenFileInfo{path,O_RDONLY});
      if(host_file::seek(fd,f.offset,SEEK_SET)!=f.offset)throw std::runtime_error("cannot restore file position");
    }
  } catch(...) {for(auto [id,fd]:opened)host_file::close(fd);throw;}
  // Preallocate serialized graphics storage before committing.
  checkpoint::Archive graphics;graphics(d.graphics);graphics.reading=true;
  host::shutdown_audio();
  std::copy(s.ram.begin(),s.ram.end(),i.memory);
  std::copy(d.scratchpad.begin(),d.scratchpad.end(),i.scratchpad.begin());
  std::copy(d.video_memory.begin(),d.video_memory.end(),i.video_memory.begin());
  std::copy(d.volatile_memory.begin(),d.volatile_memory.end(),i.volatile_memory.begin());
  mpeg_state::reset_media_engines();
  if(startup) i.threads=std::move(d.threads);
  else {
    for(auto& [id,t]:d.threads) {
      auto old=i.threads.find(id);
      if(old!=i.threads.end()&&s.live.contains(id)) {
        *old->second->state=*t->state;
        old->second->wakeup_count=t->wakeup_count;
        old->second->checkpoint_interrupts=t->checkpoint_interrupts;
        old->second->result=t->result;
        old->second->finished=t->finished.load();
      }
    }
    // Inactive thread objects contain no runnable host stack.
    for(auto it=i.threads.begin();it!=i.threads.end();) {
      if(!s.live.contains(it->first)) {
        if(it->second->host_thread.joinable())it->second->host_thread.join();
        it=i.threads.erase(it);
      } else ++it;
    }
    for(auto& [id,t]:d.threads)if(!s.live.contains(id))i.threads.emplace(id,t);
  }
  for(auto& [id,t]:i.threads)if(t->state) {
    auto& cpu=*t->state;cpu.memory=i.memory;cpu.memory_size=i.memory_size;cpu.memory_base=i.memory_base;
    prepare_state_for_thread(i,cpu);cpu.direct_memory_access=false;cpu.dispatch_route_hint=0xffffffffU;
  }
#define RESTORE(field) i.field=std::move(d.field)
  RESTORE(semaphores);RESTORE(mutexes);RESTORE(event_flags);RESTORE(mailboxes);
  RESTORE(memory_blocks);RESTORE(fixed_pools);RESTORE(variable_pools);RESTORE(callbacks);
  RESTORE(ge_callbacks);RESTORE(modules);RESTORE(next_file);RESTORE(next_uid);
  RESTORE(heap_cursor);RESTORE(free_heap_blocks);RESTORE(stack_cursor);RESTORE(ge_scheduler);
  RESTORE(file_views);RESTORE(sector_files);RESTORE(async_results);RESTORE(directories);RESTORE(current_directory);
#undef RESTORE
  graphics(i.graphics);
  if(startup) i.sub_interrupts=std::move(d.sub_interrupts);
  else for(auto& [id,saved]:d.sub_interrupts) {
    auto& target=*i.sub_interrupts.at(id);
    target.handler=saved->handler;target.argument=saved->argument;
    target.firings=saved->firings;target.enabled=saved->enabled;target.cancelled=saved->cancelled;
    target.changed.notify_all();
  }
  for(auto [id,fd]:i.files)host_file::close(fd);
  i.files=std::move(opened);
  i.open_file_info=std::move(opened_info);
  i.displayed_frames=d.displayed_frames.load();i.submitted_ge_lists=d.submitted_ge_lists.load();
  if (terminal_pause) frozen_elapsed = s.elapsed;
  i.start_monotonic_microseconds=host::monotonic_microseconds()-s.elapsed;
  i.start_unix_seconds=d.start_unix_seconds;
  audio_state::channels()=s.channels;audio_state::output2()=s.output2;
  ctrl_state::settings()=s.controls;sas_state::cores()=std::move(s.sas);
  atrac_state::decoders()=std::move(s.atrac);
  thread_status::snapshots().clear();
  host::reset_checkpoint_renderer();
  if(startup)for(auto& [id,intr]:i.sub_interrupts) {
    if(intr->enabled&&!intr->cancelled) {
      if(!intr->checkpoint_callback_state)throw std::runtime_error("missing interrupt context");
      auto cpu=*intr->checkpoint_callback_state;
      cpu.memory=i.memory;cpu.memory_size=i.memory_size;cpu.memory_base=i.memory_base;
      prepare_state_for_thread(i,cpu);
      cpu.gpr[4]=intr->interrupt_number;cpu.gpr[5]=intr->sub_interrupt_number;
      sceKernelEnableSubIntr(i,cpu);
    }
  }
  if(startup)for(auto id:s.live) {
    auto t=i.threads.at(id);
    t->finished=false;
    t->host_thread=std::thread([t,&i]{
      current_thread_id=t->uid;guest_interrupts_enabled=t->checkpoint_interrupts;
      execute_guest(i,*t->state);
      t->result=static_cast<std::int32_t>(t->state->gpr[2]);t->finished=true;
    });
  }
}
bool Runtime::save_checkpoint(const std::filesystem::path& path) {
  try {
    std::unique_ptr<checkpoint::Image> image;
    {
      std::optional<CheckpointBarrier> barrier;
      if (!terminal_pause) barrier.emplace(*implementation_);
      image=capture_checkpoint(*implementation_);
    }
    write_checkpoint(path,*image);
    host::checkpoint_notification("Saved "+path.stem().string());
    std::fprintf(stderr,"[savestate] saved %s (%zu guest threads)\n",path.string().c_str(),image->live.size());
    return true;
  }catch(const std::exception& e){std::fprintf(stderr,"[savestate] save failed: %s\n",e.what());host::checkpoint_notification(std::string("Save failed: ")+e.what());return false;}
}
bool Runtime::load_checkpoint(const std::filesystem::path& path,bool startup) {
  try {
    auto image=read_checkpoint(path,*implementation_);
    if(startup)apply_checkpoint(*implementation_,*image,true);
    else {
      std::optional<CheckpointBarrier> barrier;
      if (!terminal_pause) barrier.emplace(*implementation_);
      checkpoint_supported(*implementation_);
      apply_checkpoint(*implementation_,*image,false);
    }
    host::checkpoint_notification("Loaded "+path.stem().string());
    std::fprintf(stderr,"[savestate] loaded %s\n",path.string().c_str());return true;
  }catch(const std::exception& e){std::fprintf(stderr,"[savestate] load failed: %s\n",e.what());host::checkpoint_notification(std::string("Load failed: ")+e.what());return false;}
}
void Runtime::service_checkpoints() {
  const char* control=std::getenv("RGL_STATE_CONTROL");if(!control)return;
  auto dir=std::filesystem::path(control);
  for(const auto* action:{"save","load"}) {
    auto request=dir/(std::string(action)+".request");
    std::ifstream f(request);if(!f)continue;
    std::string path;std::getline(f,path);f.close();std::filesystem::remove(request);
    if(path.empty())path=(dir/"slot1.rgs").string();
    const bool ok=std::string_view(action)=="save"?save_checkpoint(path):load_checkpoint(path);
    std::ofstream(dir/(std::string(action)+".result"),std::ios::binary)<<(ok?"ok":"failed")<<'\n';
  }
}
