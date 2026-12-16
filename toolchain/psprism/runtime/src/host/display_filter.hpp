// Presentation-only pass. The texture used by the game remains untouched.
constexpr const char *filterNames[] = {
    "Original",    "Bilinear", "Sharp Bilinear (scanlines)",
    "Advanced AA", "LCD3x",    "Sharp Bilinear",
    "Scale2x"};
unsigned filterIndex{};
int smoothingPercent{};

struct DisplayFilter {
  GLuint program{}, framebuffer{}, output{}, upload{};
  CpuFrame frame;
  bool failed{};
  PFNGLCREATESHADERPROC CreateShader{};
  PFNGLSHADERSOURCEPROC ShaderSource{};
  PFNGLCOMPILESHADERPROC CompileShader{};
  PFNGLGETSHADERIVPROC GetShaderiv{};
  PFNGLGETSHADERINFOLOGPROC GetShaderInfoLog{};
  PFNGLCREATEPROGRAMPROC CreateProgram{};
  PFNGLATTACHSHADERPROC AttachShader{};
  PFNGLLINKPROGRAMPROC LinkProgram{};
  PFNGLDELETESHADERPROC DeleteShader{};
  PFNGLGETPROGRAMIVPROC GetProgramiv{};
  PFNGLGETPROGRAMINFOLOGPROC GetProgramInfoLog{};
  PFNGLUSEPROGRAMPROC UseProgram{};
  PFNGLGETUNIFORMLOCATIONPROC GetUniformLocation{};
  PFNGLUNIFORM1IPROC Uniform1i{};
  PFNGLUNIFORM2FPROC Uniform2f{};

  bool init() {
#define LOAD_GL(name)                                                          \
  if (!(name = reinterpret_cast<decltype(name)>(                               \
            SDL_GL_GetProcAddress("gl" #name))))                               \
  return false
    LOAD_GL(CreateShader);
    LOAD_GL(ShaderSource);
    LOAD_GL(CompileShader);
    LOAD_GL(GetShaderiv);
    LOAD_GL(GetShaderInfoLog);
    LOAD_GL(CreateProgram);
    LOAD_GL(AttachShader);
    LOAD_GL(LinkProgram);
    LOAD_GL(DeleteShader);
    LOAD_GL(GetProgramiv);
    LOAD_GL(GetProgramInfoLog);
    LOAD_GL(UseProgram);
    LOAD_GL(GetUniformLocation);
    LOAD_GL(Uniform1i);
    LOAD_GL(Uniform2f);
#undef LOAD_GL
    const char *src = R"GLSL(#version 120
uniform sampler2D source;
uniform vec2 pixels, storageSize, outputSize;
uniform int mode, flipY, smoothing;
vec3 rawTap(vec2 p) {
    return texture2D(source, clamp(p, vec2(.5), pixels-.5)/storageSize).rgb;
}
// Smooth each source sample before edge tests, sharpening and display masks.
vec3 tap(vec2 p) {
    vec3 center=rawTap(p);
    if(smoothing==0) return center;
    vec2 a=vec2(.65,.65), b=vec2(-.65,.65);
    vec3 soft=rawTap(p-a)+rawTap(p+a)+rawTap(p-b)+rawTap(p+b);
    return mix(center,.25*soft,float(smoothing)*.01);
}
float difference(vec3 a, vec3 b) {
    vec3 d=abs(a-b);
    return max(d.r,max(d.g,d.b));
}
bool same(vec3 a, vec3 b) { return difference(a,b) < .045; }

// Reflect each quadrant onto the upper left corner of the source pixel.
vec3 scalePixel(vec2 uv) {
    vec2 grid=min(pixels,vec2(480.,272.));
    vec2 stepSize=pixels/grid;
    vec2 f=fract(uv*grid)-.5;
    vec2 c=(floor(uv*grid)+.5)*stepSize;
    vec2 x=vec2(f.x<0.?-stepSize.x:stepSize.x,0.);
    vec2 y=vec2(0.,f.y<0.?-stepSize.y:stepSize.y);
    vec3 e=tap(c), b=tap(c-y), h=tap(c+y), d=tap(c-x), r=tap(c+x);
    if(same(b,h)||same(d,r)) return e;
    return same(b,d)?(d+b)*.5:e;
}
vec3 filtered(vec2 uv) {
    vec2 p=uv*pixels;
    if(mode==6) return scalePixel(uv);
    if(mode==0) return tap(floor(p)+.5);
    if(mode==1) return tap(p);
    if(mode==4) {
        float line=cos(6.2831853*(gl_FragCoord.y-.5)*min(.5,272./outputSize.y));
        vec3 mask=vec3(.84)+.32*(1.-step(vec3(.5),abs(mod(floor(gl_FragCoord.x),3.)-vec3(0.,1.,2.))));
        return tap(p)*mask*(.93+.07*line);
    }
    vec2 x=vec2(1.,0.), y=x.yx;
    if(mode==3) {
        vec3 a=tap(p-x),b=tap(p+x),c=tap(p-y),d=tap(p+y),e=tap(p);
        float dx=difference(a,b),dy=difference(c,d);
        vec3 along=mix((a+b)*.5,(c+d)*.5,dx/(dx+dy+.001));
        return mix(e,along,.55*smoothstep(.03,.25,max(dx,dy)));
    }
    vec2 center=floor(p)+.5;
    p=center+clamp((p-center)*max(vec2(1.),floor(outputSize/pixels)),vec2(-.5),vec2(.5));
    vec3 color=tap(p);
    color+=.18*(color-.25*(tap(p-x)+tap(p+x)+tap(p-y)+tap(p+y)));
    if(mode==2) color*=.88+.12*cos(6.2831853*(gl_FragCoord.y-.5)*min(.5,272./outputSize.y));
    return color;
}
void main() {
    vec2 uv=gl_FragCoord.xy/outputSize;
    if(flipY!=0) uv.y=1.-uv.y;
    gl_FragColor=vec4(filtered(uv),1.);
}
)GLSL";
    GLuint shader = CreateShader(GL_FRAGMENT_SHADER);
    ShaderSource(shader, 1, &src, nullptr);
    CompileShader(shader);
    GLint ok{};
    char log[2048]{};
    GetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
      GetShaderInfoLog(shader, sizeof log, nullptr, log);
      std::fprintf(stderr, "[filter] compile: %s\n", log);
      DeleteShader(shader);
      return false;
    }
    program = CreateProgram();
    AttachShader(program, shader);
    DeleteShader(shader);
    LinkProgram(program);
    GetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
      GetProgramInfoLog(program, sizeof log, nullptr, log);
      std::fprintf(stderr, "[filter] link: %s\n", log);
      return false;
    }
    gen_framebuffers(1, &framebuffer);
    glGenTextures(1, &output);
    glGenTextures(1, &upload);
    return true;
  }

  bool draw(const RenderTarget *target, const CpuFrame &cpu,
            int previewWidth = 0, int previewHeight = 0) {
    if ((!previewWidth && !filterIndex && !smoothingPercent) || failed ||
        (!target && cpu.pixels.empty()))
      return false;
    int w{}, h{};
    if (SDL_GetRendererOutputSize(presentation_renderer, &w, &h) || w <= 0 ||
        h <= 0)
      return false;
    // Use SDL's final pixel dimensions. Recomputing the aspect fit can
    // differ by one column and break the LCD mask's RGB sequence.
    int logicalWidth{}, logicalHeight{};
    SDL_RenderGetLogicalSize(presentation_renderer, &logicalWidth,
                             &logicalHeight);
    if (logicalWidth > 0 && logicalHeight > 0) {
      float sx{}, sy{};
      SDL_RenderGetScale(presentation_renderer, &sx, &sy);
      w = std::max(1, int(std::lround(logicalWidth * sx)));
      h = std::max(1, int(std::lround(logicalHeight * sy)));
    }
    if (previewWidth) {
      w = previewWidth;
      h = previewHeight;
    }
    if (!program && !init()) {
      failed = true;
      checkpoint_notification("Filters unavailable on this OpenGL driver");
      return false;
    }
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    bind_framebuffer(GL_FRAMEBUFFER, framebuffer);
    if (frame.width != unsigned(w) || frame.height != unsigned(h)) {
      glBindTexture(GL_TEXTURE_2D, output);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
      glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA,
                   GL_UNSIGNED_BYTE, nullptr);
      framebuffer_texture_2d(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                             GL_TEXTURE_2D, output, 0);
      if (check_framebuffer_status(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        bind_framebuffer(GL_FRAMEBUFFER, 0);
        glPopAttrib();
        failed = true;
        checkpoint_notification("Filter framebuffer unavailable");
        return false;
      }
      frame.width = w;
      frame.height = h;
      frame.pixels.resize(size_t(w) * h * 4);
      std::fprintf(stderr, "[filter] output %dx%d\n", w, h);
    }
    glViewport(0, 0, w, h);
    for (auto cap : {GL_DEPTH_TEST, GL_STENCIL_TEST, GL_BLEND, GL_ALPHA_TEST,
                     GL_SCISSOR_TEST, GL_CULL_FACE})
      glDisable(cap);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glBindTexture(GL_TEXTURE_2D, target ? target->color : upload);
    GLint minFilter{}, magFilter{};
    glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &minFilter);
    glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, &magFilter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    if (!target)
      glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, cpu.width, cpu.height, 0,
                   GL_RGBA, GL_UNSIGNED_BYTE, cpu.pixels.data());
    UseProgram(program);
    auto uniform = [this](const char *name) {
      return GetUniformLocation(program, name);
    };
    Uniform1i(uniform("source"), 0);
    Uniform1i(uniform("mode"), filterIndex);
    Uniform1i(uniform("flipY"), target != nullptr);
    Uniform1i(uniform("smoothing"), smoothingPercent);
    Uniform2f(
        uniform("pixels"),
        target ? std::min(target->width, 480U) * render_scale() : cpu.width,
        target ? std::min(target->height, 272U) * render_scale() : cpu.height);
    Uniform2f(uniform("storageSize"),
              target ? target->width * render_scale() : cpu.width,
              target ? target->height * render_scale() : cpu.height);
    Uniform2f(uniform("outputSize"), w, h);
    glRectf(-1, -1, 1, 1);
    UseProgram(0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, minFilter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, magFilter);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, frame.pixels.data());
    bind_framebuffer(GL_FRAMEBUFFER, 0);
    glPopAttrib();
    return true;
  }
};
