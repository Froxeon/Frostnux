#include <fxpch.h>
#include "Renderer2D.h"

namespace Frostnux
{

	static GLuint s_VAO = 0, s_VBO = 0, s_EBO = 0;
	static GLuint s_ShaderProgram = 0;
	static GLint  s_uResolution = -1;
	static GLint  s_uTexture = -1;
	static std::vector<Vertex2D> s_Vertices;
	static size_t s_QuadCount = 0;
	static GLsizeiptr s_VboCapacity = 0;
	static size_t s_EboQuads = 0;
	static GLuint s_CurrentTexture = 0;
	static float s_WindowW = 0, s_WindowH = 0;
	static std::vector<glm::vec4> s_ClipStack;

	static void ApplyClip()
	{
		if (s_ClipStack.empty())
		{
			glDisable(GL_SCISSOR_TEST);
			return;
		}

		const glm::vec4& r = s_ClipStack.back();

		GLint vp[4];
		glGetIntegerv(GL_VIEWPORT, vp);

		const float sx = (s_WindowW > 0.0f) ? (static_cast<float>(vp[2]) / s_WindowW) : 1.0f;
		const float sy = (s_WindowH > 0.0f) ? (static_cast<float>(vp[3]) / s_WindowH) : 1.0f;

		const int px = static_cast<int>(static_cast<float>(vp[0]) + r.x * sx);
		const int py = static_cast<int>(static_cast<float>(vp[1]) + (s_WindowH - r.y - r.w) * sy);
		const int pw = static_cast<int>(r.z * sx);
		const int ph = static_cast<int>(r.w * sy);

		glEnable(GL_SCISSOR_TEST);
		glScissor(px, py, (pw > 0) ? pw : 0, (ph > 0) ? ph : 0);
	}

	const char* vertSrc = R"(
		#version 330 core
		layout (location = 0) in vec2 a_Pos;
		layout (location = 1) in vec2 a_TexCoord;
		layout (location = 2) in vec4 a_Color;
		layout (location = 3) in float a_TexId;
		layout (location = 4) in vec2 a_LocalPos;
		layout (location = 5) in float a_Radius;
		layout (location = 6) in vec2 a_BoxSize;
		
		out vec2 v_TexCoord;
		out vec4 v_Color;
		flat out float v_TexId;
		out vec2 v_LocalPos;
		out float v_Radius;
		out vec2 v_BoxSize;

		uniform vec2 u_Resolution;

		void main()
		{
			vec2 ndc;
			ndc.x = (a_Pos.x / u_Resolution.x) * 2.0 - 1.0;
			ndc.y = 1.0 - (a_Pos.y / u_Resolution.y) * 2.0;
			gl_Position = vec4(ndc, 0.0, 1.0);
			v_TexCoord = a_TexCoord;
			v_Color = a_Color;
			v_TexId = a_TexId;
			
			v_LocalPos = a_LocalPos;
			v_Radius = a_Radius;
			v_BoxSize = a_BoxSize;
		}
	)";

	const char* fragSrc = R"(
		#version 330 core
		in vec2 v_TexCoord;
		in vec4 v_Color;
		flat in float v_TexId;
		in vec2 v_LocalPos;
		in float v_Radius;
		in vec2 v_BoxSize;
		
		out vec4 FragColor;
		uniform sampler2D u_Texture;

		float sdRoundBox(vec2 p, vec2 b, float r)
		{
			vec2 q = abs(p - b * 0.5) - b * 0.5 + r;
			return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;
		}
		
		void main()
		{
			vec4 finalColor = v_Color;

			if (v_Radius > 0.0)
			{
				float d = sdRoundBox(v_LocalPos, v_BoxSize, v_Radius);
				
				float aa = 1.0 - smoothstep(-1.0, 0.0, d);
				if (aa <= 0.0) discard;
				
				finalColor.a *= aa;
			}

			vec4 texColor = vec4(1.0);
			if (v_TexId > 1.5)
			{
				texColor = texture(u_Texture, v_TexCoord);
			}
			else if (v_TexId > 0.5)
			{
				float alpha = texture(u_Texture, v_TexCoord).r;
				texColor = vec4(1.0, 1.0, 1.0, alpha);
			}
			
			FragColor = finalColor * texColor;
		}
	)";

	static GLuint CompileShader(const char* source, GLenum type)
	{
		GLuint shader = glCreateShader(type);
		glShaderSource(shader, 1, &source, nullptr);
		glCompileShader(shader);
		int success;
		glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
		if (!success)
		{
			char infoLog[512];
			glGetShaderInfoLog(shader, 512, nullptr, infoLog);
			FX_CORE_ERROR("Shader error: {}", infoLog);
		}
		return shader;
	}

	static uint32_t PackColor(float r, float g, float b, float a)
	{
		const auto c = [](float v) -> uint32_t
			{
				const float clamped = std::clamp(v, 0.0f, 1.0f);
				return static_cast<uint32_t>(clamped * 255.0f + 0.5f);
			};
		return c(r) | (c(g) << 8) | (c(b) << 16) | (c(a) << 24);
	}

	static Vertex2D MakeVertex(float x, float y, float u, float v, float r, float g, float b, float a, float texId, float lx = 0.0f, float ly = 0.0f, float radius = 0.0f, float bw = 0.0f, float bh = 0.0f)
	{
		return Vertex2D{ x, y, u, v, PackColor(r, g, b, a), static_cast<uint8_t>(texId),{ 0, 0, 0 }, lx, ly, radius, bw, bh };
	}

	static void AddQuad(const Vertex2D& v0, const Vertex2D& v1, const Vertex2D& v2, const Vertex2D& v3)
	{
		s_Vertices.push_back(v0);
		s_Vertices.push_back(v1);
		s_Vertices.push_back(v2);
		s_Vertices.push_back(v3);
		++s_QuadCount;
	}

	static void EnsureQuadCapacity(size_t quads)
	{
		if (quads <= s_EboQuads)
			return;

		size_t capacity = s_EboQuads ? s_EboQuads : 4096;
		while (capacity < quads)
			capacity *= 2;

		std::vector<GLuint> indices(capacity * 6);
		for (size_t i = 0; i < capacity; ++i)
		{
			const GLuint base = static_cast<GLuint>(i * 4);
			GLuint* out = indices.data() + i * 6;
			out[0] = base;
			out[1] = base + 1;
			out[2] = base + 2;
			out[3] = base + 2;
			out[4] = base + 3;
			out[5] = base;
		}

		glBindVertexArray(s_VAO);
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s_EBO);
		glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(indices.size() * sizeof(GLuint)), indices.data(), GL_STATIC_DRAW);
		glBindVertexArray(0);

		s_EboQuads = capacity;
	}

	void Renderer2D::Init()
	{
		FX_CORE_INFO("Renderer2D: Compiling shaders...");
		GLuint vs = CompileShader(vertSrc, GL_VERTEX_SHADER);
		GLuint fs = CompileShader(fragSrc, GL_FRAGMENT_SHADER);

		s_ShaderProgram = glCreateProgram();
		glAttachShader(s_ShaderProgram, vs);
		glAttachShader(s_ShaderProgram, fs);
		glLinkProgram(s_ShaderProgram);

		GLint success;
		glGetProgramiv(s_ShaderProgram, GL_LINK_STATUS, &success);
		if (!success)
		{
			char infoLog[512];
			glGetProgramInfoLog(s_ShaderProgram, 512, nullptr, infoLog);
			FX_CORE_ERROR("Shader Link Failed: {}", infoLog);
			return;
		}
		glDeleteShader(vs);
		glDeleteShader(fs);

		s_uResolution = glGetUniformLocation(s_ShaderProgram, "u_Resolution");
		s_uTexture = glGetUniformLocation(s_ShaderProgram, "u_Texture");

		FX_CORE_INFO("Renderer2D: Generating VAO/VBO...");
		glGenVertexArrays(1, &s_VAO);
		glGenBuffers(1, &s_VBO);
		glGenBuffers(1, &s_EBO);

		if (s_VAO == 0 || s_VBO == 0)
		{
			FX_CORE_ERROR("Failed to generate VAO/VBO");
			return;
		}

		glBindVertexArray(s_VAO);
		glBindBuffer(GL_ARRAY_BUFFER, s_VBO);

		glEnableVertexAttribArray(0);
		glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex2D), (void*)offsetof(Vertex2D, x));
		glEnableVertexAttribArray(1);
		glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex2D), (void*)offsetof(Vertex2D, u));
		glEnableVertexAttribArray(2);
		glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex2D), (void*)offsetof(Vertex2D, rgba));
		glEnableVertexAttribArray(3);
		glVertexAttribPointer(3, 1, GL_UNSIGNED_BYTE, GL_FALSE, sizeof(Vertex2D), (void*)offsetof(Vertex2D, texId));
		glEnableVertexAttribArray(4);
		glVertexAttribPointer(4, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex2D), (void*)offsetof(Vertex2D, lx));
		glEnableVertexAttribArray(5);
		glVertexAttribPointer(5, 1, GL_FLOAT, GL_FALSE, sizeof(Vertex2D), (void*)offsetof(Vertex2D, radius));
		glEnableVertexAttribArray(6);
		glVertexAttribPointer(6, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex2D), (void*)offsetof(Vertex2D, bw));

		glBindVertexArray(0);
		s_Vertices.reserve(1 << 18);
		EnsureQuadCapacity(4096);

		glUseProgram(s_ShaderProgram);
		if (s_uTexture >= 0)
			glUniform1i(s_uTexture, 0);
		glUseProgram(0);

		glDisable(GL_DEPTH_TEST);
		glDisable(GL_CULL_FACE);
		glEnable(GL_BLEND);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

		FX_CORE_INFO("Renderer2D: Init success!");
	}

	void Renderer2D::Shutdown()
	{
		if (s_EBO) glDeleteBuffers(1, &s_EBO);
		if (s_VBO) glDeleteBuffers(1, &s_VBO);
		if (s_VAO) glDeleteVertexArrays(1, &s_VAO);
		if (s_ShaderProgram) glDeleteProgram(s_ShaderProgram);
		s_EBO = s_VBO = s_VAO = s_ShaderProgram = 0;
		s_uResolution = s_uTexture = -1;
		s_EboQuads = 0;
		s_QuadCount = 0;
		s_CurrentTexture = 0;
		s_Vertices.clear();
		s_VboCapacity = 0;
		s_Vertices.shrink_to_fit();
	}

	void Renderer2D::Begin(float width, float height)
	{
		s_WindowW = width;
		s_WindowH = height;
		s_Vertices.clear();
		s_QuadCount = 0;
		s_CurrentTexture = 0;
		s_ClipStack.clear();
		glDisable(GL_SCISSOR_TEST);
	}

	void Renderer2D::End()
	{
		Flush();
	}

	void Renderer2D::PushClip(float x, float y, float w, float h)
	{
		Flush();

		glm::vec4 r(x, y, w, h);

		if (!s_ClipStack.empty())
		{
			const glm::vec4& p = s_ClipStack.back();
			const float x0 = std::max(p.x, r.x);
			const float y0 = std::max(p.y, r.y);
			const float x1 = std::min(p.x + p.z, r.x + r.z);
			const float y1 = std::min(p.y + p.w, r.y + r.w);
			r = glm::vec4(x0, y0, std::max(0.0f, x1 - x0), std::max(0.0f, y1 - y0));
		}

		s_ClipStack.push_back(r);
		ApplyClip();
	}

	void Renderer2D::PopClip()
	{
		Flush();

		if (!s_ClipStack.empty())
			s_ClipStack.pop_back();

		ApplyClip();
	}

	void Renderer2D::DrawQuad(float x, float y, float w, float h, float r, float g, float b, float a)
	{
		if (s_CurrentTexture != 0)
			Flush();

		AddQuad(
			MakeVertex(x, y, 0, 0, r, g, b, a, 0.0f),
			MakeVertex(x + w, y, 0, 0, r, g, b, a, 0.0f),
			MakeVertex(x + w, y + h, 0, 0, r, g, b, a, 0.0f),
			MakeVertex(x, y + h, 0, 0, r, g, b, a, 0.0f));
	}

	void Renderer2D::DrawRoundedQuad(float x, float y, float w, float h, float radius, float r, float g, float b, float a)
	{
		if (s_CurrentTexture != 0)
			Flush();

		const float maxR = std::min(w, h) * 0.5f;
		const float rad = std::min(radius, maxR);

		AddQuad(
			MakeVertex(x, y, 0, 0, r, g, b, a, 0.0f, 0, 0, rad, w, h),
			MakeVertex(x + w, y, 0, 0, r, g, b, a, 0.0f, w, 0, rad, w, h),
			MakeVertex(x + w, y + h, 0, 0, r, g, b, a, 0.0f, w, h, rad, w, h),
			MakeVertex(x, y + h, 0, 0, r, g, b, a, 0.0f, 0, h, rad, w, h));
	}

	void Renderer2D::DrawTextQuad(float x, float y, float w, float h, float u0, float v0, float u1, float v1, GLuint textureId, float r, float g, float b, float a)
	{
		if (s_CurrentTexture != textureId)
		{
			Flush();
			s_CurrentTexture = textureId;
		}

		AddQuad(
			MakeVertex(x, y, u0, v0, r, g, b, a, 1.0f),
			MakeVertex(x + w, y, u1, v0, r, g, b, a, 1.0f),
			MakeVertex(x + w, y + h, u1, v1, r, g, b, a, 1.0f),
			MakeVertex(x, y + h, u0, v1, r, g, b, a, 1.0f));
	}

	void Renderer2D::DrawLine(float x1, float y1, float x2, float y2, float thickness, float r, float g, float b, float a)
	{
		const float dx = x2 - x1;
		const float dy = y2 - y1;
		const float len = std::sqrt(dx * dx + dy * dy);
		if (len == 0)
			return;
		const float nx = -dy / len * (thickness * 0.5f);
		const float ny = dx / len * (thickness * 0.5f);

		if (s_CurrentTexture != 0)
			Flush();

		AddQuad(
			MakeVertex(x1 + nx, y1 + ny, 0, 0, r, g, b, a, 0.0f),
			MakeVertex(x1 - nx, y1 - ny, 0, 0, r, g, b, a, 0.0f),
			MakeVertex(x2 - nx, y2 - ny, 0, 0, r, g, b, a, 0.0f),
			MakeVertex(x2 + nx, y2 + ny, 0, 0, r, g, b, a, 0.0f));
	}

	void Renderer2D::Flush()
	{
		if (s_Vertices.empty())
			return;

		glUseProgram(s_ShaderProgram);
		if (s_uResolution >= 0)
			glUniform2f(s_uResolution, s_WindowW, s_WindowH);

		if (s_CurrentTexture != 0)
		{
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, s_CurrentTexture);
		}

		EnsureQuadCapacity(s_QuadCount);

		glBindVertexArray(s_VAO);
		glBindBuffer(GL_ARRAY_BUFFER, s_VBO);

		const GLsizeiptr bytes = static_cast<GLsizeiptr>(s_Vertices.size() * sizeof(Vertex2D));
		if (bytes > s_VboCapacity)
		{
			glBufferData(GL_ARRAY_BUFFER, bytes, s_Vertices.data(), GL_STREAM_DRAW);
			s_VboCapacity = bytes;
		}
		else
		{
			glBufferData(GL_ARRAY_BUFFER, s_VboCapacity, nullptr, GL_STREAM_DRAW);
			glBufferSubData(GL_ARRAY_BUFFER, 0, bytes, s_Vertices.data());
		}

		glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(s_QuadCount * 6), GL_UNSIGNED_INT, nullptr);
		glBindVertexArray(0);

		s_Vertices.clear();
		s_QuadCount = 0;
		s_CurrentTexture = 0;
	}

	void Renderer2D::DrawCircle(float cx, float cy, float radius, float r, float g, float b, float a)
	{
		DrawRoundedQuad(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f, radius, r, g, b, a);
	}

	void Renderer2D::DrawTriangle(float x1, float y1, float x2, float y2, float x3, float y3, float r, float g, float b, float a)
	{
		if (s_CurrentTexture != 0)
			Flush();

		AddQuad(
			MakeVertex(x1, y1, 0, 0, r, g, b, a, 0.0f),
			MakeVertex(x2, y2, 0, 0, r, g, b, a, 0.0f),
			MakeVertex(x3, y3, 0, 0, r, g, b, a, 0.0f),
			MakeVertex(x3, y3, 0, 0, r, g, b, a, 0.0f));
	}

	void Renderer2D::DrawImageQuad(float x, float y, float w, float h, float u0, float v0, float u1, float v1, GLuint textureId, float r, float g, float b, float a)
	{
		if (s_CurrentTexture != textureId)
		{
			Flush();
			s_CurrentTexture = textureId;
		}

		AddQuad(
			MakeVertex(x, y, u0, v0, r, g, b, a, 2.0f),
			MakeVertex(x + w, y, u1, v0, r, g, b, a, 2.0f),
			MakeVertex(x + w, y + h, u1, v1, r, g, b, a, 2.0f),
			MakeVertex(x, y + h, u0, v1, r, g, b, a, 2.0f));
	}

}
