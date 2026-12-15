import unreal as u
from pathlib import Path
u.EditorAssetLibrary.make_directory('/Game/UI')
if not u.EditorAssetLibrary.does_asset_exist('/Game/UI/F_AfterglowCN'):
    factory=u.TrueTypeFontFactory()
    opts=factory.get_editor_property('import_options')
    data=opts.get_editor_property('data')
    text=''.join(p.read_text(encoding='utf-8') for p in Path(__file__).parent.glob('*.py'))
    chars=''.join(sorted(set(c for c in text if ord(c)>255)))
    for key,value in dict(font_name='Microsoft YaHei',height=32.,chars=chars,
                          include_ascii_range=True,texture_page_width=2048,
                          texture_page_max_height=2048,use_distance_field_alpha=True,
                          distance_field_scale_factor=4,enable_antialiasing=True).items():
        data.set_editor_property(key,value)
    opts.set_editor_property('data',data)
    factory.set_editor_property('bPropertiesConfigured',True)
    factory.set_editor_property('bFontSelected',True)
    font=u.AssetToolsHelpers.get_asset_tools().create_asset('F_AfterglowCN','/Game/UI',u.Font,factory)
    assert font,'Chinese font creation failed'
    u.EditorAssetLibrary.save_loaded_asset(font)
    u.log('AFTERGLOW_CN_FONT_CREATED '+str(len(font.get_editor_property('characters'))))
