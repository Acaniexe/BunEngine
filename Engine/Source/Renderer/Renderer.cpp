#include "Renderer.h"
#include <Core/Logger.h>
#include <array>
#include <filesystem>
#include <string>

#if defined(_WIN32)
#include <windows.h>
#elif defined(__linux__)
#include <unistd.h>
#include <limits.h>
#endif

namespace Bun::Renderer
{

    Renderer::Renderer() = default;

    void Renderer::Init(Window &window)
    {
        m_Window = &window;

#if defined(BUN_PLATFORM_WINDOWS)
        const char *layerOS = "Win";
#else
        const char *layerOS = "Linux";
#endif

        std::filesystem::path rootPath;
#if defined(_WIN32)
        char exePath[MAX_PATH];
        GetModuleFileNameA(nullptr, exePath, MAX_PATH);

        rootPath = std::filesystem::path(exePath)
                       .parent_path()
                       .parent_path()
                       .parent_path()
                       .string();

#elif defined(__linux__)
        char exePath[PATH_MAX];
        ssize_t pathLength = readlink("/proc/self/exe", exePath, sizeof(exePath) - 1);

        if (pathLength == -1)
        {
            BUN_FATAL("Failed to retrieve executable path.");
            return;
        }

        exePath[pathLength] = '\0';

        rootPath = std::filesystem::path(exePath)
                       .parent_path()
                       .parent_path()
                       .parent_path()
                       .string();

#else
#error Unsupported platform

#endif

        m_Context.SetLayerPath((std::filesystem::path(rootPath) / "Engine" / "ThirdParty" / "Vulkan" / "Layers" / layerOS).string());
        m_Context.Init(window.GetNativeHandle());

        m_Swapchain.Init(m_Context, window.GetWidth(), window.GetHeight());

        m_DepthImage.Init(
            m_Context, window.GetWidth(), window.GetHeight(),
            VK_FORMAT_D32_SFLOAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);

        m_RenderPass.Init(m_Context, m_Swapchain.GetFormat(), VK_FORMAT_D32_SFLOAT);

        CreateFrameBuffers();

        LoadShaders((rootPath / "Engine" / "Shaders").string());

        m_Pipeline.Init(m_Context);
        m_Pipeline.SetShaders(*m_Shaders["triangle"].vert, *m_Shaders["triangle"].frag);
        m_Pipeline.SetRenderPass(m_RenderPass);
        m_Pipeline.SetExtent(m_Swapchain.GetExtent());
        m_Pipeline.Build();

        m_CommandBuffer.Init(m_Context, m_Swapchain.GetImageCount());

        m_CameraBuffer.Init(m_Context, sizeof(CameraData), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        m_CameraBuffer.Map();

        m_CameraDescriptor.Init(m_Context);
        m_CameraDescriptor.AddBinding(0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT);
        m_CameraDescriptor.Build();
        m_CameraDescriptor.UpdateBuffer(0, m_CameraBuffer.GetBuffer(), sizeof(CameraData));

        VkExtent2D ext = m_Swapchain.GetExtent();
        SetCamera(Math::Mat4::LookAt(Math::Vec3(0.f, 0.f, 2.f), Math::Vec3(0.f), Math::Vec3(0.f, 1.f, 0.f)),
                  Math::Mat4::Perspective(Math::ToRadians(60.f), (f32)ext.width / (f32)ext.height, 0.1f, 100.f));

        m_Sampler.Init(m_Context);

        Assets::ImageData white;
        white.width = 1; white.height = 1;
        white.pixels = { 255, 255, 255, 255 };
        m_WhiteTexture = MakeScope<Texture>();
        m_WhiteTexture->Init(m_Context, m_Sampler, white);

        m_MeshPipeline.Init(m_Context);
        m_MeshPipeline.SetShaders(*m_Shaders["mesh"].vert, *m_Shaders["mesh"].frag);
        m_MeshPipeline.SetRenderPass(m_RenderPass);
        m_MeshPipeline.SetExtent(m_Swapchain.GetExtent());
        m_MeshPipeline.SetUseVertexInput(true);
        m_MeshPipeline.AddDescriptorLayout(m_CameraDescriptor.GetLayout());
        m_MeshPipeline.AddDescriptorLayout(m_WhiteTexture->GetLayout());
        m_MeshPipeline.SetPushConstantSize(sizeof(PushData));
        m_MeshPipeline.Build();

        m_GridPipeline.Init(m_Context);
        m_GridPipeline.SetShaders(*m_Shaders["grid"].vert, *m_Shaders["grid"].frag);
        m_GridPipeline.SetRenderPass(m_RenderPass);
        m_GridPipeline.SetExtent(m_Swapchain.GetExtent());
        m_GridPipeline.AddDescriptorLayout(m_CameraDescriptor.GetLayout());
        m_GridPipeline.SetBlending(true);
        m_GridPipeline.SetDepthWrite(false);
        m_GridPipeline.SetCullBack(false);
        m_GridPipeline.Build();

        const RHI::Vertex vertices[] = {
            // +Z (front)
            {{-0.5f, -0.5f, 0.5f}, {0, 0, 1}, {0, 0}},
            {{0.5f, -0.5f, 0.5f}, {0, 0, 1}, {1, 0}},
            {{0.5f, 0.5f, 0.5f}, {0, 0, 1}, {1, 1}},
            {{-0.5f, 0.5f, 0.5f}, {0, 0, 1}, {0, 1}},
            // -Z (back)
            {{0.5f, -0.5f, -0.5f}, {0, 0, -1}, {0, 0}},
            {{-0.5f, -0.5f, -0.5f}, {0, 0, -1}, {1, 0}},
            {{-0.5f, 0.5f, -0.5f}, {0, 0, -1}, {1, 1}},
            {{0.5f, 0.5f, -0.5f}, {0, 0, -1}, {0, 1}},
            // +X (right)
            {{0.5f, -0.5f, 0.5f}, {1, 0, 0}, {0, 0}},
            {{0.5f, -0.5f, -0.5f}, {1, 0, 0}, {1, 0}},
            {{0.5f, 0.5f, -0.5f}, {1, 0, 0}, {1, 1}},
            {{0.5f, 0.5f, 0.5f}, {1, 0, 0}, {0, 1}},
            // -X (left)
            {{-0.5f, -0.5f, -0.5f}, {-1, 0, 0}, {0, 0}},
            {{-0.5f, -0.5f, 0.5f}, {-1, 0, 0}, {1, 0}},
            {{-0.5f, 0.5f, 0.5f}, {-1, 0, 0}, {1, 1}},
            {{-0.5f, 0.5f, -0.5f}, {-1, 0, 0}, {0, 1}},
            // +Y (top)
            {{-0.5f, 0.5f, 0.5f}, {0, 1, 0}, {0, 0}},
            {{0.5f, 0.5f, 0.5f}, {0, 1, 0}, {1, 0}},
            {{0.5f, 0.5f, -0.5f}, {0, 1, 0}, {1, 1}},
            {{-0.5f, 0.5f, -0.5f}, {0, 1, 0}, {0, 1}},
            // -Y (bottom)
            {{-0.5f, -0.5f, -0.5f}, {0, -1, 0}, {0, 0}},
            {{0.5f, -0.5f, -0.5f}, {0, -1, 0}, {1, 0}},
            {{0.5f, -0.5f, 0.5f}, {0, -1, 0}, {1, 1}},
            {{-0.5f, -0.5f, 0.5f}, {0, -1, 0}, {0, 1}},
        };

        u32 indices[36];
        for (u32 f = 0; f < 6; f++)
        {
            u32 b = f * 4;
            u32 *i = &indices[f * 6];
            i[0] = b;
            i[1] = b + 1;
            i[2] = b + 2;
            i[3] = b + 2;
            i[4] = b + 3;
            i[5] = b;
        }

        m_CubeVertexBuffer.InitDeviceLocal(m_Context, vertices, sizeof(vertices), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        m_CubeIndexBuffer.InitDeviceLocal(m_Context, indices, sizeof(indices), VK_BUFFER_USAGE_INDEX_BUFFER_BIT);

        BUN_INFO("Renderer Initialised.");
    }

    void Renderer::Shutdown()
    {
        vkDeviceWaitIdle(m_Context.GetDevice());
        m_WhiteTexture->Shutdown();
        m_Sampler.Shutdown();
        m_CubeIndexBuffer.Shutdown();
        m_CubeVertexBuffer.Shutdown();
        m_MeshPipeline.Shutdown();
        m_GridPipeline.Shutdown();
        m_CameraDescriptor.Shutdown();
        m_CameraBuffer.Shutdown();

        m_CommandBuffer.Shutdown();
        m_Pipeline.Shutdown();
        for (auto &[name, program] : m_Shaders)
        {
            program.vert->Shutdown();
            program.frag->Shutdown();
        }
        m_Shaders.clear();
        DestroyFrameBuffers();
        m_RenderPass.Shutdown();
        m_DepthImage.Shutdown();
        m_Swapchain.Shutdown();
        m_Context.Shutdown();

        BUN_INFO("Renderer shutdown.");
    }

    void Renderer::LoadShaders(const std::string &shaderDir)
    {
        if (!std::filesystem::exists(shaderDir))
        {
            BUN_WARN("Shader directory not found: " + shaderDir);
            return;
        }

        for (const auto &entry : std::filesystem::directory_iterator(shaderDir))
        {
            std::string path = entry.path().string();

            if (path.size() < 9 || path.substr(path.size() - 9) != ".vert.spv")
                continue;
            std::string base = path.substr(0, path.size() - 9);
            std::string name = entry.path().stem().stem().string();
            std::string fragPath = base + ".frag.spv";

            if (!std::filesystem::exists(fragPath))
            {
                BUN_WARN("No matching .frag.spv for: " + path);
                continue;
            }

            ShaderProgram program;
            program.vert = MakeScope<RHI::VulkanShader>();
            program.frag = MakeScope<RHI::VulkanShader>();
            program.vert->Init(m_Context, path, VK_SHADER_STAGE_VERTEX_BIT);
            program.frag->Init(m_Context, fragPath, VK_SHADER_STAGE_FRAGMENT_BIT);
            m_Shaders.emplace(name, std::move(program));

            BUN_INFO("Loaded shader pair: " + name);
        }
    }

    void Renderer::CreateFrameBuffers()
    {
        m_Framebuffers.resize(m_Swapchain.GetImageCount());

        for (u32 i = 0; i < m_Swapchain.GetImageCount(); i++)
        {
            std::array<VkImageView, 2> attachments = {
                m_Swapchain.GetImageView(i), m_DepthImage.GetView()};

            VkFramebufferCreateInfo framebufferInfo{};
            framebufferInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
            framebufferInfo.renderPass = m_RenderPass.GetRenderPass();
            framebufferInfo.attachmentCount = (u32)attachments.size();
            framebufferInfo.pAttachments = attachments.data();
            framebufferInfo.width = m_Swapchain.GetExtent().width;
            framebufferInfo.height = m_Swapchain.GetExtent().height;
            framebufferInfo.layers = 1;

            if (vkCreateFramebuffer(m_Context.GetDevice(), &framebufferInfo, nullptr, &m_Framebuffers[i]) != VK_SUCCESS)
                BUN_FATAL("Failed to create framebuffers!");
        }
        BUN_INFO("FrameBuffers created.");
    }

    void Renderer::DestroyFrameBuffers()
    {
        for (auto fb : m_Framebuffers)
            vkDestroyFramebuffer(m_Context.GetDevice(), fb, nullptr);
        m_Framebuffers.clear();
    }

    bool Renderer::BeginFrame()
    {
        m_CommandBuffer.WaitForFence();

        m_CurrentImageIndex = m_Swapchain.AcquireNextImage(
            m_CommandBuffer.GetImageAvailableSemaphore());

        if (m_CurrentImageIndex == UINT32_MAX)
        {
            if (m_Window)
            {
                OnResize(m_Window->GetWidth(), m_Window->GetHeight());
            }
            return false;
        }

        m_CommandBuffer.Reset();
        m_CommandBuffer.Begin();

        m_RenderPass.Begin(m_CommandBuffer.GetCommandBuffer(), m_Framebuffers[m_CurrentImageIndex], m_Swapchain.GetExtent());

        m_Pipeline.Bind(m_CommandBuffer.GetCommandBuffer());

        VkViewport viewPort{};
        viewPort.x = 0.0f;
        viewPort.y = 0.0f;
        viewPort.width = (f32)m_Swapchain.GetExtent().width;
        viewPort.height = (f32)m_Swapchain.GetExtent().height;
        viewPort.minDepth = 0.0f;
        viewPort.maxDepth = 1.0f;
        vkCmdSetViewport(m_CommandBuffer.GetCommandBuffer(), 0, 1, &viewPort);

        VkRect2D scissor{};
        scissor.offset = {0, 0};
        scissor.extent = m_Swapchain.GetExtent();
        vkCmdSetScissor(m_CommandBuffer.GetCommandBuffer(), 0, 1, &scissor);

        return true;
    }

    void Renderer::EndFrame()
    {
        m_RenderPass.End(m_CommandBuffer.GetCommandBuffer());
        m_CommandBuffer.End();
        m_CommandBuffer.Submit(m_CurrentImageIndex);

        if (m_Swapchain.Present(m_CommandBuffer.GetRenderFinishedSemaphore(m_CurrentImageIndex), m_CurrentImageIndex))
        {
            if (m_Window)
            {
                OnResize(m_Window->GetWidth(), m_Window->GetHeight());
            }
        }
    }

    void Renderer::OnResize(u32 width, u32 height)
    {
        if (width == 0 || height == 0) return;

        vkDeviceWaitIdle(m_Context.GetDevice());
        DestroyFrameBuffers();
        m_Swapchain.Recreate(width, height);

        const VkExtent2D extent = m_Swapchain.GetExtent();

        m_DepthImage.Shutdown();

        m_DepthImage.Init(m_Context, extent.width, extent.height, VK_FORMAT_D32_SFLOAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
        CreateFrameBuffers();

        BUN_INFO("Renderer resized to " + std::to_string(extent.width) + "x" + std::to_string(extent.height));
    }

    /*void Renderer::DrawTestCube(const Math::Mat4& model)
    {
        VkCommandBuffer cmd = m_CommandBuffer.GetCommandBuffer();
        m_MeshPipeline.Bind(cmd);
        vkCmdPushConstants(cmd, m_MeshPipeline.GetLayout(), VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(Math::Mat4), &model);
        VkDescriptorSet set = m_CameraDescriptor.GetSet();
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_MeshPipeline.GetLayout(), 0, 1, &set, 0, nullptr);

        VkBuffer vb = m_CubeVertexBuffer.GetBuffer();
        VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &vb, &offset);
        vkCmdBindIndexBuffer(cmd, m_CubeIndexBuffer.GetBuffer(), 0, VK_INDEX_TYPE_UINT32);
        vkCmdDrawIndexed(cmd, 36, 1, 0, 0, 0);
    }*/

    void Renderer::BindMeshState(const PushData& push, const Texture* texture)
    {
        VkCommandBuffer cmd = m_CommandBuffer.GetCommandBuffer();
        m_MeshPipeline.Bind(cmd);

        const Texture* tex = texture ? texture : m_WhiteTexture.get();
        VkDescriptorSet sets[2] = { m_CameraDescriptor.GetSet(), tex->GetSet() };
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_MeshPipeline.GetLayout(), 0, 2, sets, 0, nullptr);

        vkCmdPushConstants(cmd, m_MeshPipeline.GetLayout(), VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PushData), &push);
    }

    void Renderer::DrawCube(const PushData &push)
    {
        BindMeshState(push);
        VkCommandBuffer cmd = m_CommandBuffer.GetCommandBuffer();
        VkBuffer vb = m_CubeVertexBuffer.GetBuffer();
        VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &vb, &offset);
        vkCmdBindIndexBuffer(cmd, m_CubeIndexBuffer.GetBuffer(), 0, VK_INDEX_TYPE_UINT32);
        vkCmdDrawIndexed(cmd, 36, 1, 0, 0, 0);
    }

    Scope<Mesh> Renderer::CreateMesh(const Assets::MeshData& data)
    {
        auto mesh = MakeScope<Mesh>();
        mesh->Init(m_Context, data);
        return mesh;
    }

    void Renderer::DrawMesh(const Mesh& mesh, const Math::Mat4& model, const Math::Vec3& color, const Texture* texture)
    {
        BindMeshState({ model, Math::Vec4(0.f), Math::Vec4(color.x, color.y, color.z, 1.f) }, texture);
        VkCommandBuffer cmd = m_CommandBuffer.GetCommandBuffer();
        mesh.Bind(cmd);
        mesh.Draw(cmd);
    }

    void Renderer::DrawTestCube(const Math::Mat4 &model)
    {
        DrawCube({model, Math::Vec4(0.8f, 0.35f, 0.5f, 1.f)});
    }

    void Renderer::DrawLightMarker()
    {
        Math::Mat4 model = Math::Mat4::Translation(Math::Vec3(m_LightPos.x, m_LightPos.y, m_LightPos.z)) *
                           Math::Mat4::Scale(Math::Vec3(0.1f));
        DrawCube({model, Math::Vec4(1.f)});
    }

    void Renderer::SetCamera(const Math::Mat4 &view, const Math::Mat4 &projection)
    {
        Math::Mat4 invVP = (projection * view).Inversed();
        Math::Vec4 camPos = view.Inversed().col[3];
        CameraData data{view, projection, m_LightPos, invVP, camPos};
        m_CameraBuffer.WriteData(&data, sizeof(data));
    }

    void Renderer::SetLightPosition(const Math::Vec3& position)
    {
        m_LightPos = Math::Vec4(position.x, position.y, position.z, 0.f);
    }

    /*void Renderer::DrawDebugBox(const Math::Vec3& center, const Math::Vec3& size, const Math::Vec3& color)
    {
        Math::Mat4 model = Math::Mat4::Translation(center) * Math::Mat4::Scale(size);
        DrawCube({ model, Math::Vec4(color.x, color.y, color.z, 1.f), Math::Vec4(1.f) });
        }*/

    Scope<Texture> Renderer::CreateTexture(const Assets::ImageData& image)
    {
        auto tex = MakeScope<Texture>();
        tex->Init(m_Context, m_Sampler, image);
        return tex;
    }

    void Renderer::DrawGrid()
    {
        VkCommandBuffer cmd = m_CommandBuffer.GetCommandBuffer();
        m_GridPipeline.Bind(cmd);

        VkDescriptorSet set = m_CameraDescriptor.GetSet();
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GridPipeline.GetLayout(), 0, 1, &set, 0, nullptr);

        vkCmdDraw(cmd, 3, 1, 0, 0);
    }
}
