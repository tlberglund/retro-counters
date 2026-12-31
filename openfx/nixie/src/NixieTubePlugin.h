#pragma once

#include "ofxsImageEffect.h"

namespace nixie {

class NixieTubeGeneratorFactory : public OFX::PluginFactoryHelper<NixieTubeGeneratorFactory> {
public:
    NixieTubeGeneratorFactory();
    void load() override {}
    void unload() override {}
    void describe(OFX::ImageEffectDescriptor& desc) override;
    void describeInContext(OFX::ImageEffectDescriptor& desc, OFX::ContextEnum context) override;
    OFX::ImageEffect* createInstance(OfxImageEffectHandle handle, OFX::ContextEnum context) override;
};

class NixieTubeFilterFactory : public OFX::PluginFactoryHelper<NixieTubeFilterFactory> {
public:
    NixieTubeFilterFactory();
    void load() override {}
    void unload() override {}
    void describe(OFX::ImageEffectDescriptor& desc) override;
    void describeInContext(OFX::ImageEffectDescriptor& desc, OFX::ContextEnum context) override;
    OFX::ImageEffect* createInstance(OfxImageEffectHandle handle, OFX::ContextEnum context) override;
};

class NixieClockGeneratorFactory : public OFX::PluginFactoryHelper<NixieClockGeneratorFactory> {
public:
    NixieClockGeneratorFactory();
    void load() override {}
    void unload() override {}
    void describe(OFX::ImageEffectDescriptor& desc) override;
    void describeInContext(OFX::ImageEffectDescriptor& desc, OFX::ContextEnum context) override;
    OFX::ImageEffect* createInstance(OfxImageEffectHandle handle, OFX::ContextEnum context) override;
};

class NixieClockFilterFactory : public OFX::PluginFactoryHelper<NixieClockFilterFactory> {
public:
    NixieClockFilterFactory();
    void load() override {}
    void unload() override {}
    void describe(OFX::ImageEffectDescriptor& desc) override;
    void describeInContext(OFX::ImageEffectDescriptor& desc, OFX::ContextEnum context) override;
    OFX::ImageEffect* createInstance(OfxImageEffectHandle handle, OFX::ContextEnum context) override;
};

class NixieDateGeneratorFactory : public OFX::PluginFactoryHelper<NixieDateGeneratorFactory> {
public:
    NixieDateGeneratorFactory();
    void load() override {}
    void unload() override {}
    void describe(OFX::ImageEffectDescriptor& desc) override;
    void describeInContext(OFX::ImageEffectDescriptor& desc, OFX::ContextEnum context) override;
    OFX::ImageEffect* createInstance(OfxImageEffectHandle handle, OFX::ContextEnum context) override;
};

class NixieDateFilterFactory : public OFX::PluginFactoryHelper<NixieDateFilterFactory> {
public:
    NixieDateFilterFactory();
    void load() override {}
    void unload() override {}
    void describe(OFX::ImageEffectDescriptor& desc) override;
    void describeInContext(OFX::ImageEffectDescriptor& desc, OFX::ContextEnum context) override;
    OFX::ImageEffect* createInstance(OfxImageEffectHandle handle, OFX::ContextEnum context) override;
};

} // namespace nixie
