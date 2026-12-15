"""Create the screen-space Widget Blueprint for GPT's inner monologue."""
import unreal as u

from workshop_story import WIDGET_ASSET, TEXT_NAME


def install():
    if u.EditorAssetLibrary.does_asset_exist(WIDGET_ASSET):
        return
    folder, name = WIDGET_ASSET.rsplit('/', 1)
    factory = u.WidgetBlueprintFactory()
    factory.set_editor_property('parent_class', u.UserWidget.static_class())
    blueprint = u.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, u.WidgetBlueprint, factory)
    if not blueprint:
        raise RuntimeError('Unable to create the story Widget Blueprint.')

    add = u.EditorUtilityLibrary.add_source_widget
    add(blueprint, u.CanvasPanel.static_class(), 'SubtitleCanvas', u.Name('None'))
    backdrop = add(blueprint, u.Border.static_class(), 'SubtitleBackdrop', 'SubtitleCanvas')
    slot = u.WidgetLayoutLibrary.slot_as_canvas_slot(backdrop)
    slot.set_anchors(u.Anchors(minimum=u.Vector2D(.16, .89), maximum=u.Vector2D(.84, .89)))
    slot.set_alignment(u.Vector2D(0., 1.))
    slot.set_offsets(u.Margin(0., 0., 0., 0.))
    slot.set_auto_size(True)
    backdrop.set_brush_color(u.LinearColor(.009, .025, .029, .83))
    backdrop.set_padding(u.Margin(20., 12., 20., 12.))

    text = add(blueprint, u.TextBlock.static_class(), TEXT_NAME, 'SubtitleBackdrop')
    text.set_auto_wrap_text(True)
    text.set_editor_property('justification', u.TextJustify.CENTER)
    text.set_font(u.SlateFontInfo(font_object=u.load_asset('/Engine/EngineFonts/Roboto'),
                                 typeface_font_name='Regular', size=29.))
    text.set_shadow_offset(u.Vector2D(0., 1.))
    text.set_shadow_color_and_opacity(u.LinearColor(0., 0., 0., .9))
    u.BlueprintEditorLibrary.compile_blueprint(blueprint)
    if not u.EditorAssetLibrary.save_loaded_asset(blueprint):
        raise RuntimeError('Unable to save the story Widget Blueprint.')
